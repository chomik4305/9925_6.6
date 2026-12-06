#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-only
set -euo pipefail

if (( $# < 4 || $# > 5 )); then
    echo "Usage: $0 OUT_DIR R0S_REFERENCE MKBOOTIMG_PY MODULES_INSTALL_ROOT [r0s|b0s]" >&2
    exit 2
fi

root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd -P)
out=$(realpath -- "$1")
reference=$(realpath -- "$2")
mkbootimg=$(realpath -- "$3")
installed=$(realpath -- "$4")
device=${5:-r0s}
case "$device" in
    r0s|b0s) ;;
    *) echo "Unknown device: $device" >&2; exit 2 ;;
esac
board=exynos/device/univ/universal9925
soc=exynos/soc-series/pamir-android15
dtbdir="$out/../$board/arch/arm64/boot/dts/exynos-base-dts"
version=$(<"$out/include/config/kernel.release")
commit=$(<"$out/$device/reference-commit")
kernel="$out/arch/arm64/boot/Image"

for file in "$kernel" "$out/$device/dtbo.img" "$out/$device/mkdtboimg.py" "$mkbootimg"; do
    if [[ ! -s "$file" ]]; then
        echo "Missing build output or tool $file" >&2
        exit 1
    fi
done

stage=$(mktemp -d "$out/$device/package.XXXXXX")
trap 'rm -rf -- "$stage"' EXIT

git -C "$reference" archive "$commit" build/ramdisk build/dtconfigs/s5e9925.cfg |
    tar -xf - -C "$stage"
ramdisk="$stage/build/ramdisk"
boot="$ramdisk/boot/boot_ramdisk00"
vendor="$ramdisk/vendor_boot/ramdisk00"
cp -a "$ramdisk/boot/device/$device/." "$boot/system/etc/ramdisk/"
cp -a "$ramdisk/vendor_boot/vendor_firmware/$device/." "$vendor/"

if [[ "$device" == b0s ]]; then
    install -d "$vendor/lib/firmware"
    for fw in b0_vl53l5.bin b0_00_generic_xtalk_shape.bin; do
        install -m 0644 "$vendor/vendor/firmware/$fw" "$vendor/lib/firmware/$fw"
    done
fi

case "$device" in
    b0s) abox_firmware_dir=${B0S_ABOX_FIRMWARE_DIR:-} ;;
    r0s) abox_firmware_dir=${R0S_ABOX_FIRMWARE_DIR:-} ;;
esac
if [[ -n "$abox_firmware_dir" ]]; then
    install -d "$vendor/lib/firmware"
    for fw in abox_tplg.bin sectiongraph_tplg.bin calliope_dram.bin calliope_sram.bin; do
        install -m 0644 "$abox_firmware_dir/$fw" "$vendor/lib/firmware/$fw"
    done
fi

module_root="$stage/modules/lib/modules"
module_source="$installed/lib/modules/$version"
mkdir -p "$module_root/$version"
depmod_tree="$module_root/$version"

while IFS= read -r -d '' module; do
    name=${module##*/}
    if [[ -e "$depmod_tree/$name" ]]; then
        echo "Duplicate module name $name" >&2
        exit 1
    fi
    cp -- "$module" "$depmod_tree/$name"
done < <(find "$module_source" -type f -name '*.ko' -print0)

# Keep Samsung's DLKM blocklists when selecting first-stage modules.
blocklist="$stage/modules.blocklist"
sed -n '/^_\(SYSTEM\|VENDOR\)_DLKM_BLOCKLIST = \[/,/^\]/p' "$root/$soc/s5e9925_modules.bzl" |
    awk -F '"' 'NF > 1 {n=split($2,path,"/"); print path[n]}' > "$blocklist"

{
    sed -n '/^_VENDOR_EARLY_MODULE_LIST = \[/,/^\]/p' "$root/$soc/s5e9925_modules.bzl" |
        awk -F '"' 'NF > 1 {n=split($2,path,"/"); print path[n]}' |
        awk '/^exynos_mct_v2\.ko$/ {print "clk_exynos.ko"} {print}'
    if [[ -n "${R0S_MODULE_ORDER:-}" ]]; then
        while IFS= read -r name; do
            if [[ "$name" != */* && -f "$depmod_tree/$name" ]]; then
                printf '%s\n' "$name"
            fi
        done < "$R0S_MODULE_ORDER"
    fi
    sed -n '/^_VENDOR_MODULE_LIST = \[/,/^\]/p' "$root/$soc/s5e9925_modules.bzl" |
        awk -F '"' 'NF > 1 {n=split($2,path,"/"); print path[n]}' |
        while IFS= read -r name; do
            if [[ -f "$depmod_tree/$name" ]]; then
                printf '%s\n' "$name"
            fi
        done
    if grep -qx 'CONFIG_R0S_QCA6490=m' "$out/.config"; then
        printf '%s\n' mhi.ko qrtr.ko qrtr-mhi.ko qmi_helpers.ko cfg80211.ko \
            cnss_utils.ko wlan_firmware_service.ko cnss_plat_ipc_qmi_svc.ko cnss2.ko wlan.ko
    fi
    (cd -- "$depmod_tree" && find . -maxdepth 1 -name '*.ko' -printf '%f\n' | LC_ALL=C sort)
} | awk 'FILENAME == ARGV[1] { blocked[$0] = 1; next }
        !blocked[$0] && !seen[$0]++' "$blocklist" - > "$depmod_tree/modules.load"

while IFS= read -r name; do
    if [[ ! -s "$depmod_tree/$name" ]]; then
        echo "Missing required module $name" >&2
        exit 1
    fi
done < "$depmod_tree/modules.load"

cp "$module_source/modules.builtin" "$module_source/modules.builtin.modinfo" "$depmod_tree/"
cp "$depmod_tree/modules.load" "$depmod_tree/modules.order"
depmod -b "$stage/modules" -a "$version"
sed -E 's@([^[:space:]:]+\.ko)@/lib/modules/\1@g' \
    "$depmod_tree/modules.dep" > "$module_root/modules.dep"
mv "$depmod_tree/"*.ko "$depmod_tree/modules.alias" "$depmod_tree/modules.softdep" \
    "$depmod_tree/modules.load" "$module_root/"
rm -rf -- "$depmod_tree"
cp "$root/$board/vendor_boot.modules.options" "$module_root/modules.options"

pack_ramdisk() (
    cd -- "$1"
    find . -mindepth 1 -print0 | LC_ALL=C sort -z |
        cpio --null -o -H newc -R 0:0 --quiet | lz4 -l -c > "$2"
)

pack_ramdisk "$boot" "$stage/boot.cpio.lz4"
pack_ramdisk "$vendor" "$stage/vendor.cpio.lz4"
pack_ramdisk "$stage/modules" "$stage/modules.cpio.lz4"
if [[ "${R0S_DIAGNOSTIC:-0}" == 1 ]] || grep -qx 'CONFIG_TZDEV=m' "$out/.config"; then
    mkdir "$stage/r0s-dtb"
    "$out/scripts/dtc/dtc" -q -I dtb -O dts "$dtbdir/s5e9925.dtb" \
        > "$stage/r0s.dts"
    if grep -qx 'CONFIG_TZDEV=m' "$out/.config"; then
        # Enable DMA bouncing on r0s so UFS can use a 32-bit DMA aperture.
        sed -i '/^[[:space:]]*bootargs = /s/ swiotlb=noforce\([ "]\)/\1/' "$stage/r0s.dts"
        sed -i "0,/^[[:space:]]*compatible = /{ /^[[:space:]]*compatible = /s/;$/, \"samsung,$device\";/; }" "$stage/r0s.dts"
        # Match the r0s vendor DTB's Teegris interrupt specifiers.
        cat >> "$stage/r0s.dts" <<'DTS'

&{/reserved-memory} {
	/*
	 * Keep the low RAM block containing the observed UFS S2MPU faults
	 * out of the page allocator. Leave the firmware protection in place.
	 */
	ufs-dma-guard@80000000 {
		reg = <0x0 0x80000000 0x200000>;
	};
};

/ {
	teegris {
		compatible = "samsung,teegris";
		interrupts = <0 900 4 0>, <0 901 4 0>;
	};
};
DTS
    fi
    if [[ "${R0S_DIAGNOSTIC:-0}" == 1 ]]; then
        # DSS matches log sinks by compatible, leaving this carveout to pstore.
        cat >> "$stage/r0s.dts" <<'DTS'

&{/reserved-memory/log_kernel} {
	compatible = "ramoops";
	record-size = <0x80000>;
	console-size = <0x100000>;
};
DTS
    fi
    "$out/scripts/dtc/dtc" -q -I dts -O dtb "$stage/r0s.dts" \
        -o "$stage/r0s-dtb/s5e9925.dtb"
    dtbdir="$stage/r0s-dtb"
fi
python3 "$out/$device/mkdtboimg.py" cfg_create "$stage/dtb.img" \
    "$stage/build/dtconfigs/s5e9925.cfg" -d "$dtbdir"

python3 "$mkbootimg" --header_version 4 --kernel "$kernel" \
    --ramdisk "$stage/boot.cpio.lz4" --os_version "${R0S_OS_VERSION:-16.0.0}" \
    --os_patch_level "${R0S_OS_PATCH_LEVEL:-2026-05}" --output "$stage/boot.img"
python3 "$mkbootimg" --header_version 4 --vendor_cmdline "bootconfig loop.max_part=7" \
    --dtb "$stage/dtb.img" --vendor_bootconfig "$ramdisk/bootconfig" \
    --ramdisk_type 1 --ramdisk_name "" --vendor_ramdisk_fragment "$stage/vendor.cpio.lz4" \
    --ramdisk_type 3 --ramdisk_name dlkm --vendor_ramdisk_fragment "$stage/modules.cpio.lz4" \
    --vendor_boot "$stage/vendor_boot.img"

mkdir -p "$out/$device/images"
install -m 0644 "$stage/boot.img" "$stage/vendor_boot.img" "$out/$device/dtbo.img" \
    "$out/$device/images/"
