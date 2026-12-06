# SPDX-License-Identifier: GPL-2.0-only
"""Adapt the decompiled stock r0s display node to the Pamir panel driver."""

import re
import sys


def match(pattern, source):
    results = re.findall(pattern, source, re.MULTILINE)
    if len(results) != 1:
        raise ValueError(f"Expected one stock property matching {pattern}")
    return results[0]


def adapt_panel(source, device="r0s"):
    # The stock driver drives reset low then high with an active-high
    # descriptor. The pa1q driver asserts then releases the descriptor,
    # so describe the r0s reset line as active-low.
    reset_pattern = (r'(^\s*cs40l26a@40 \{[^}]*?reset-gpios = '
                     r'<0x[0-9a-f]+ 0x00 )0x00>;')
    if device == "r0s":
        match(reset_pattern, source)
    source = re.sub(reset_pattern, r'\g<1>0x01>;', source, flags=re.MULTILINE)

    # The 6.6 MAX77705 estimator reads the calibration from the gauge.
    # The stock r0s DT stores the same data in the battery node.
    capacity = match(r'^\s*battery,ttf_capacity = (<[^>]+>);$', source)
    cv_data = match(r'^\s*battery,cv_data = (<[^>]+>);$', source)
    gauge = match(r'^([ \t]*max77705-fuelgauge \{\n[ \t]*status = "okay";)$', source)
    indent = gauge.splitlines()[-1].split('status')[0]
    source = source.replace(gauge, f"{gauge}\n{indent}fuelgauge,ttf_capacity = {capacity};"
                            f"\n{indent}fuelgauge,cv_data = {cv_data};", 1)

    fragment = match(r'^\s*drmpanel0 = "/(fragment@\d+)/__overlay__/drmpanel";$',
                     source)
    supplies = {}
    for prop, node in (("vci", "ddi-vci"), ("vddi", "ddi-vdd3"),
                       ("vddr", "ddr-vddr")):
        supplies[prop] = match(
            rf"^\s*{node} \{{\n\s*regulator = <(0x[0-9a-f]+)>;\n\s*type = ",
            source)

    # DSIM looks up PLL parameters by the DRM mode's exact name.
    if device == "r0s":
        for mode, suffix in (("60", "ns"), ("120", "hs"), ("30", "ns")):
            old = f'mode-name = "1080x2340@{mode}{suffix}";'
            if source.count(old) != 1:
                raise ValueError(f"Expected one stock r0s mode {old}")
            source = source.replace(old, f'mode-name = "1080x2340@{mode}";')

    # Overlay application may reverse sibling order. Preserve the stock
    # DAI indices used by the audio HAL's PCM device numbers.
    sound = match(r'(?s)(^\t{3}sound \{\n.*?^\t{3}\};$)', source)
    link_index = 0

    def index_link(node):
        nonlocal link_index
        link = f"{node[0]}\n\t\t\t\t\tsamsung,dai-link-index = <{link_index}>;"
        link_index += 1
        return link

    indexed_sound = re.sub(r'^\t{4}[a-z0-9_]+ \{$', index_link, sound,
                           flags=re.MULTILINE)
    if not link_index:
        raise ValueError("No stock r0s audio links found")
    source = source.replace(sound, indexed_sound, 1)

    # The source already has explicit overlay fixup nodes. Add local fixups
    # for the three references to regulators defined by this same overlay.
    compatible = {"r0s": "samsung,s6e3fac-rainbow-r0",
                  "b0s": "samsung,s6e3hae-rainbow-b0"}[device]
    lines = [source, f'&{{/{fragment}/__overlay__/drmpanel}} {{',
             f'\tcompatible = "{compatible}";']
    if device == "b0s":
        suffix = match(r'^\s*dqe-suffix = "([^"]+)";$', source)
        lines.append(f'\tdqe-suffix = "{suffix}";')
    lines.extend(f"\t{prop}-supply = <{phandle}>;"
                 for prop, phandle in supplies.items())
    lines.extend(("};", "&{/__local_fixups__} {", f"\t{fragment} {{",
                  "\t\t__overlay__ {", "\t\t\tdrmpanel {"))
    lines.extend(f"\t\t\t\t{prop}-supply = <0>;" for prop in supplies)
    lines.extend(("\t\t\t};", "\t\t};", "\t};", "};", ""))
    if device == "b0s":
        for node, regulator_properties in (
            ("uwb_spi@0", ("nxp,vdd", "nxp,vdd-rf")),
            ("vl53l5@0", ("stm,io_vdd", "stm,a_vdd")),
        ):
            fragment_name, node_data = match(
                rf'(?ms)^\t(fragment@[^\s]+) \{{(?:(?!^\tfragment@).)*?'
                rf'^\t{{3}}{node} \{{(.*?)^\t{{3}}\}};', source)
            rails = {}
            for prop in regulator_properties:
                rail = match(rf'^\t{{4}}{re.escape(prop)} = "([^"]+)";$', node_data)
                if prop.startswith("nxp,"):
                    regulator_id = match(r"^l(\d+)_reg$", rail)
                    regulator = match(rf'^\t{{5}}LDO{regulator_id} '
                                      r'\{[^}]+?phandle = <(0x[0-9a-f]+)>;', source)
                else:
                    regulator = match(rf'^\t{{6}}regulator-name = "{rail}";'
                                      r'[^}]+?phandle = <(0x[0-9a-f]+)>;', source)
                rails[rail] = regulator

            lines.append(f"&{{/{fragment_name}/__overlay__/{node}}} {{")
            lines.extend(f"\t{rail}-supply = <{regulator}>;"
                         for rail, regulator in rails.items())
            lines.extend(("};", "&{/__local_fixups__} {", f"\t{fragment_name} {{",
                          "\t\t__overlay__ {", f"\t\t\t{node} {{"))
            lines.extend(f"\t\t\t\t{rail}-supply = <0>;" for rail in rails)
            lines.extend(("\t\t\t};", "\t\t};", "\t};", "};", ""))

    next_fragment = max(int(index) for index in re.findall(
        r'^\tfragment@(\d+) \{$', source, re.MULTILINE)) + 1
    lines.append("&{/} {")
    for index, path in enumerate(("/camera_dma_heap", "/camera_uncached_dma_heap",
                                  "/reserved-memory/camera-cma"), next_fragment):
        lines.extend((f"\tfragment@{index} {{", f'\t\ttarget-path = "{path}";',
                      "\t\t__overlay__ {", '\t\t\tstatus = "okay";',
                      "\t\t};", "\t};"))
    # Stock S5E9925 exposes the CSIS elastic buffer as a separate device.
    lines.extend((f"\tfragment@{index + 1} {{", '\t\ttarget-path = "/";',
                  "\t\t__overlay__ {", "\t\t\tcamif-ebuf@17152000 {",
                  '\t\t\t\tcompatible = "samsung,camif-ebuf";',
                  "\t\t\t\treg = <0x0 0x17152000 0x1000>;",
                  "\t\t\t\tinterrupts = <0x0 0x184 0x4 0x0>;",
                  "\t\t\t\tnum_of_ebuf = <4>;",
                  '\t\t\t\tstatus = "okay";',
                  "\t\t\t};", "\t\t};", "\t};"))
    lines.extend(("};", ""))
    return "\n".join(lines)


if __name__ == "__main__":
    try:
        sys.stdout.write(adapt_panel(sys.stdin.read(), sys.argv[1] if len(sys.argv) > 1 else "r0s"))
    except ValueError as error:
        sys.exit(str(error))
