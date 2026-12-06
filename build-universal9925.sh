#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-only
set -euo pipefail

if (( $# < 1 || $# > 2 )); then
    echo "Usage: [R0S_REFERENCE=/path/to/5.10/repository] $0 OUT_DIR [dtbs|all]" >&2
    exit 2
fi

target=${2:-all}
device=${S5E9925_DEVICE:-r0s}
case "$device" in
    r0s) revisions=(19 20 21 23 24 25 26 27) ;;
    b0s) revisions=(19 21 24 26 27 28)
        : "${R0S_REFERENCE:?b0s requires the stock S5E9925 reference tree}" ;;
    *) echo "Unknown device: $device" >&2; exit 2 ;;
esac
case "$target" in
    dtbs|all) ;;
    *) echo "Unknown build target: $target" >&2; exit 2 ;;
esac

if [[ -n "${R0S_REFERENCE:-}" ]]; then
    R0S_REFERENCE=$(cd -- "$R0S_REFERENCE" && pwd -P)
fi

root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd -P)
soc=exynos/soc-series/pamir-android15
board=exynos/device/univ/universal9925
gpu=exynos/external-modules/sgpu
camera=exynos/external-modules/camera
grip=exynos/device/erd/erd8825/drivers/sensors_lego
fingerprint=exynos/device/erd/erd8825/drivers/fingerprint
tzdev=exynos/device/erd/erd8825/drivers/tee/tzdev
vib_info=exynos/device/erd/erd8825/drivers/vibrator/common/vib_info
dts=$board/arch/arm64/boot/dts
if [[ ! -L "$root/$dts/exynos-base-dts" ]]; then
    echo "Check out this repository on a case-sensitive filesystem with symlink support." >&2
    exit 1
fi
netfilter="$root/kernel-6.6/net/netfilter"
if [[ ! -f "$netfilter/xt_TCPMSS.c" || ! -f "$netfilter/xt_tcpmss.c" ]] ||
    cmp -s "$netfilter/xt_TCPMSS.c" "$netfilter/xt_tcpmss.c"; then
    echo "The Netfilter TCPMSS target and tcpmss match require separate source files. Use a fresh checkout on a case-sensitive filesystem." >&2
    exit 1
fi

mkdir -p -- "$1"
out=$(cd -- "$1" && pwd -P)
# Kbuild places outputs for sibling source trees under ../exynos.
if [[ "$out" == "$root" || "$out" == "$root/"* ]]; then
    echo "Use a dedicated output parent outside the source checkout." >&2
    exit 1
fi

cd -- "$root/kernel-6.6"
export KCONFIG_EXT_PREFIX=../$board/
export KCONFIG_EXT_SOC_PREFIX=../$soc/
export KCONFIG_EXT_MODULES_PREFIX=../exynos/external-modules/
export KCONFIG_R0S_REUSE_PREFIX=
if [[ -n "${R0S_REFERENCE:-}" ]]; then
    export KCONFIG_R0S_REUSE_PREFIX=../$board/r0s/
fi

kmake() {
    make -j"${JOBS:-$(nproc)}" O="$out" ARCH=arm64 LLVM="${LLVM:-1}" \
        ROOT_DIR="$root" KERNEL_DIR=kernel-6.6 KERNEL_SRC="$PWD" EXYNOS_SOC=s5e9925 \
        EXYNOS_SOC_DIR="$soc" "$@"
}

build_r0s_wlan() {
    local qca_patch="$root/$board/r0s/qca6490-linux-6.6.patch"
    local patch_hash source_dir stage chipset utils cnss client includes
    local qca_path=drivers/net/wireless/qualcomm/qca6490

    patch_hash=$(sha256sum "$qca_patch")
    source_dir="$out/r0s/qca6490-$r0s_commit-${patch_hash:0:16}"
    if [[ ! -d "$source_dir" ]]; then
        stage=$(mktemp -d "$out/r0s/qca6490-src.XXXXXX")
        git -C "$R0S_REFERENCE" archive "$r0s_commit" \
            "$qca_path" drivers/net/wireless/cnss2 drivers/net/wireless/cnss_utils \
            include/linux/cnss_plat_ipc_qmi.h include/net/{cnss2,cnss_nl,cnss_prealloc,cnss_utils}.h |
            tar -xf - -C "$stage"
        patch --batch --forward --silent -d "$stage" -p1 < "$qca_patch"
        mv -T -- "$stage" "$source_dir"
    fi

    chipset="$source_dir/$qca_path"
    utils="$source_dir/drivers/net/wireless/cnss_utils"
    cnss="$source_dir/drivers/net/wireless/cnss2"
    client="$chipset/qcacld-3.0"
    if [[ ! -L "$client/cmn" ]]; then
        ln -s ../qca-wifi-host-cmn "$client/cmn"
    fi

    includes="-I$source_dir/include -I$root/$soc/include"
    kmake M="$utils" CONFIG_CNSS_UTILS=m CONFIG_CNSS_QMI_SVC=m \
        CONFIG_CNSS_PLAT_IPC_QMI_SVC=m \
        KCFLAGS="$includes -I$root/exynos/device/erd/erd8825/include -DCONFIG_CNSS_PLAT_IPC_QMI_SVC_MODULE=1" modules
    kmake M="$cnss" CONFIG_CNSS2=m CONFIG_CNSS2_QMI=y \
        KCFLAGS="$includes -I$utils -DCONFIG_CNSS2_MODULE=1 -DCONFIG_CNSS2_QMI=1 -DCONFIG_SEC_SS_CNSS_FEATURE_SYSFS -DCONFIG_CNSS_PLAT_IPC_QMI_SVC_MODULE=1" \
        KBUILD_EXTRA_SYMBOLS="$soc_symbols $utils/Module.symvers" modules
    kmake M="$client" WLAN_ROOT="$client" WLAN_COMMON_INC="$chipset/qca-wifi-host-cmn" \
        WLAN_FW_API="$chipset/fw-api" CONFIG_CNSS_QCA6490=y CONFIG_CNSS2_MODULE=y CONFIG_CNSS_UTILS=m \
        CONFIG_ROME_IF=pci CONFIG_QCA_CLD_WLAN=m CONFIG_QCA_CLD_WLAN_PROFILE=qca6490 \
        CONFIG_QCA_WIFI_ISOC=0 CONFIG_QCA_WIFI_2_0=1 MODNAME=wlan \
        KCFLAGS="$includes -DCONFIG_CNSS2_MODULE=1 -DCONFIG_CNSS_UTILS_MODULE=1 -Wno-error=implicit-fallthrough" \
        KBUILD_EXTRA_SYMBOLS="$soc_symbols $utils/Module.symvers $cnss/Module.symvers" modules

    wifi_module_trees=("$utils" "$cnss" "$client")
}

build_b0s_laser() {
    local laser_patch="$root/$board/b0s/vl53l5-linux-6.6.patch"
    local patch_hash stage
    local source_path=drivers/sensors/vl53l5

    patch_hash=$(sha256sum "$laser_patch")
    laser_tree="$out/b0s/vl53l5-$r0s_commit-${patch_hash:0:16}"
    if [[ ! -d "$laser_tree" ]]; then
        stage=$(mktemp -d "$out/b0s/vl53l5-src.XXXXXX")
        git -C "$R0S_REFERENCE" archive "$r0s_commit:$source_path" |
            tar -xf - -C "$stage"
        patch --batch --forward --silent -d "$stage" -p1 < "$laser_patch"
        mkdir -p "$stage/inc/uapi/linux/sensor"
        git -C "$R0S_REFERENCE" show "$r0s_commit:include/uapi/linux/sensor/range_sensor.h" \
            > "$stage/inc/uapi/linux/sensor/range_sensor.h"
        git -C "$R0S_REFERENCE" show "$r0s_commit:include/linux/sensor/sensors_core.h" \
            > "$stage/inc/sensors_core.h"
        mv -T -- "$stage" "$laser_tree"
    fi

    kmake M="$laser_tree" CONFIG_SENSORS_VL53L5=m \
        KCFLAGS="$common_cflags -DCONFIG_SENSORS_VL53L5_SUPPORT_UAPI=1 -DCONFIG_SENSORS_VL53L5_SUPPORT_KERNEL_INTERFACE=1 -DCONFIG_SENSORS_VL53L5_SLSI=1 -I$root/$soc/include" \
        KBUILD_EXTRA_SYMBOLS="$out/../$grip/Module.symvers $soc_symbols" modules
}

build_b0s_wlan() {
    local wlan_patch="$root/$board/b0s/bcm4389-linux-6.6.patch"
    local patch_hash stage
    local source_path=drivers/net/wireless/broadcom/bcmdhd_101_24
    local driver_flags="$common_cflags -I$root/$soc/include -I$root/$board/include"

    patch_hash=$(sha256sum "$wlan_patch")
    local wlan_tree="$out/b0s/bcm4389-$r0s_commit-${patch_hash:0:16}"
    if [[ ! -d "$wlan_tree" ]]; then
        stage=$(mktemp -d "$out/b0s/bcm4389-src.XXXXXX")
        git -C "$R0S_REFERENCE" archive "$r0s_commit:$source_path" |
            tar -xf - -C "$stage"
        patch --batch --forward --silent -d "$stage" -p1 < "$wlan_patch"
        mkdir -p "$stage/include/linux"
        git -C "$R0S_REFERENCE" show "$r0s_commit:include/linux/wlan_plat.h" \
            > "$stage/include/linux/wlan_plat.h"
        mv -T -- "$stage" "$wlan_tree"
    fi

    driver_flags+=" -DCONFIG_BROADCOM_WIFI_RESERVED_MEM=1 -DCONFIG_WLAN_REGION_CODE=100"
    driver_flags+=" -DCONFIG_BCMDHD_PCIE=1 -DCONFIG_BCMDHD_OOB_HOST_WAKE=1 -DCONFIG_BCMDHD_GET_OOB_STATE=1"
    driver_flags+=' -DCONFIG_BCMDHD_FW_PATH=\"/firmware/bcmdhd_sta.bin\" -DCONFIG_BCMDHD_NVRAM_PATH=\"/firmware/nvram.txt\"'
    kmake M="$wlan_tree" CONFIG_ARCH_TEGRA= CONFIG_BCM4389=m CONFIG_BCMDHD_PCIE=y \
        CONFIG_BCMDHD_OOB_HOST_WAKE=y CONFIG_BCMDHD_GET_OOB_STATE=y CONFIG_BCM_DHD_WLAN=y \
        CONFIG_BROADCOM_WIFI=y CONFIG_WLAN_REGION_CODE=100 CONFIG_WIFI_BROADCOM_COB=y \
        CONFIG_WLAIBSS=y CONFIG_WL_RELMCAST=y CONFIG_BROADCOM_WIFI_RESERVED_MEM=y \
        CONFIG_BCMDHD_PREALLOC_MEMDUMP=y KCFLAGS="$driver_flags" \
        KBUILD_EXTRA_SYMBOLS="$soc_symbols $out/../$board/Module.symvers" modules
    wifi_module_trees=("$wlan_tree")
}

board_fragments=("../$board/arch/arm64/configs/user.fragment")
if [[ -n "${R0S_REFERENCE:-}" ]]; then
    board_fragments+=("../$board/arch/arm64/configs/r0s.fragment")
    if [[ "$device" == b0s ]]; then
        board_fragments+=("../$board/arch/arm64/configs/b0s.fragment")
    fi
fi

KCONFIG_CONFIG="$out/.config" scripts/kconfig/merge_config.sh -m \
    arch/arm64/configs/gki_defconfig \
    "../$soc/arch/arm64/configs/s5e9925_base.fragment" \
    "../$board/arch/arm64/configs/universal9925.fragment" \
    "${board_fragments[@]}"
case "$device" in
    b0s) abox_firmware_dir=${B0S_ABOX_FIRMWARE_DIR:-} ;;
    r0s) abox_firmware_dir=${R0S_ABOX_FIRMWARE_DIR:-} ;;
esac
if [[ -n "${R0S_REFERENCE:-}" && -n "$abox_firmware_dir" ]]; then
    firmware_dir=$(realpath -- "$abox_firmware_dir")
    scripts/config --file "$out/.config" --set-str EXTRA_FIRMWARE \
        "abox_tplg.bin sectiongraph_tplg.bin calliope_dram.bin calliope_sram.bin"
    scripts/config --file "$out/.config" --set-str EXTRA_FIRMWARE_DIR "$firmware_dir"
fi
if [[ -n "${R0S_REFERENCE:-}" && "${R0S_ENABLE_SSP:-0}" == 1 ]]; then
    scripts/config --file "$out/.config" --enable R0S_SENSORHUB_SSP
fi
kmake olddefconfig

kmake dtbs dtstree="../$dts" DTC_FLAGS=-@ \
    DTC_INCLUDE="$root/$soc/include/dtc $PWD/scripts/dtc/include-prefixes"
dtout="$out/../$dts"
mkdir -p "$out/merged-dtbs"
for revision in rev00 rev17 rev1b; do
    name="s5e9925-universal9925_$revision"
    "$out/scripts/dtc/fdtoverlay" -i "$dtout/exynos-base-dts/s5e9925.dtb" \
        -o "$out/merged-dtbs/$name.dtb" "$dtout/univ/$name.dtbo"
done

if [[ -n "${R0S_REFERENCE:-}" ]]; then
    # Compile the reference board overlays with their embedded fixup tables.
    # Applying these overlays checks phandle resolution against the 6.6 base.
    mkdir -p "$out/$device"
    r0s_commit=$(git -C "$R0S_REFERENCE" rev-parse HEAD)
    for revision in "${revisions[@]}"; do
        name="${device}_eur_openx_w01_r$revision"
        git -C "$R0S_REFERENCE" show \
            "$r0s_commit:arch/arm64/boot/dts/samsung/$device/$name.dts" |
            python3 "$root/$dts/r0s-panel.py" "$device" > "$out/$device/$name.dts"
        "$out/scripts/dtc/dtc" -q -I dts -O dtb \
            -o "$out/$device/$name.dtbo" "$out/$device/$name.dts"
        "$out/scripts/dtc/fdtoverlay" -i "$dtout/exynos-base-dts/s5e9925.dtb" \
            -o "$out/$device/$name.dtb" "$out/$device/$name.dtbo"
    done
    git -C "$R0S_REFERENCE" show "$r0s_commit:toolchain/mkdtboimg.py" \
        > "$out/$device/mkdtboimg.py"
    git -C "$R0S_REFERENCE" show "$r0s_commit:build/dtconfigs/$device.cfg" \
        > "$out/$device/$device.cfg"
    python3 "$out/$device/mkdtboimg.py" cfg_create "$out/$device/dtbo.img" \
        "$out/$device/$device.cfg" -d "$out/$device"
    printf '%s\n' "$r0s_commit" > "$out/$device/reference-commit"
fi

if [[ "$target" == all ]]; then
    common_cflags=-D__ANDROID_COMMON_KERNEL__
    kmake KCFLAGS="$common_cflags" Image modules
    sensor_symbols=
    if grep -qx 'CONFIG_R0S_SENSORHUB_SSP=y' "$out/.config"; then
        kmake KCFLAGS="$common_cflags" M="../$grip" sensor_core.ko
        sensor_symbols="$out/../$grip/Module.symvers"
    fi
    kmake KCFLAGS="$common_cflags -I$PWD" M="../$soc" \
        KBUILD_EXTRA_SYMBOLS="$sensor_symbols" modules
    soc_symbols="$out/../$soc/Module.symvers"
    kmake KCFLAGS="$common_cflags -I$root/$soc/include" M="../$board" \
        KBUILD_EXTRA_SYMBOLS="$soc_symbols" modules
    kmake KCFLAGS="$common_cflags -I$root/$soc/include" M="../$gpu" \
        KBUILD_EXTRA_SYMBOLS="$soc_symbols" modules
    module_trees=("$soc" "$board" "$gpu")
    external_module_trees=()
    wifi_module_trees=()

    if [[ -n "${R0S_REFERENCE:-}" ]]; then
        kmake KCFLAGS="$common_cflags -I$root/$board/include" M="../$grip" \
            KBUILD_EXTRA_SYMBOLS="$soc_symbols $out/../$board/Module.symvers" modules
        kmake KCFLAGS="$common_cflags -I$root/$soc/include" M="../$fingerprint" \
            KBUILD_EXTRA_SYMBOLS="$soc_symbols $out/../$board/Module.symvers" modules
        kmake KCFLAGS="$common_cflags -I$root/$soc/include" M="../$tzdev" \
            KBUILD_EXTRA_SYMBOLS="$soc_symbols" modules
        camera_symbols="$soc_symbols $out/../$board/Module.symvers"
        if grep -qx 'CONFIG_SENSORS_VL53L5=m' "$out/.config"; then
            build_b0s_laser
            external_module_trees+=("$laser_tree")
            camera_symbols+=" $laser_tree/Module.symvers"
        fi
        kmake KCFLAGS="$common_cflags -I$root/$board/include -I$root/$soc/include" M="../$camera" \
            KBUILD_EXTRA_SYMBOLS="$camera_symbols" modules
        kmake KCFLAGS="$common_cflags" M="../$vib_info" modules
        module_trees+=("$grip" "$fingerprint" "$tzdev" "$camera" "$vib_info")
    fi

    if grep -qx 'CONFIG_R0S_QCA6490=m' "$out/.config"; then
        build_r0s_wlan
    elif grep -qx 'CONFIG_B0S_BCM4389=m' "$out/.config"; then
        build_b0s_wlan
    fi

    if [[ -n "${R0S_REFERENCE:-}" && -n "${MKBOOTIMG:-}" ]]; then
        install_root=$(mktemp -d "$out/$device/install.XXXXXX")
        trap 'rm -rf -- "$install_root"' EXIT
        kmake INSTALL_MOD_PATH="$install_root" INSTALL_MOD_STRIP=1 modules_install
        for module_tree in "${module_trees[@]}"; do
            kmake M="../$module_tree" INSTALL_MOD_PATH="$install_root" \
                INSTALL_MOD_STRIP=1 modules_install
        done
        for module_tree in "${external_module_trees[@]}" "${wifi_module_trees[@]}"; do
            kmake M="$module_tree" INSTALL_MOD_PATH="$install_root" INSTALL_MOD_STRIP=1 modules_install
        done
        bash "$root/package-r0s.sh" "$out" "$R0S_REFERENCE" "$MKBOOTIMG" "$install_root" "$device"
    fi
fi
