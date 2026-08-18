#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
fix_eide_h7.py - Auto-patch EIDE eide.yml for STM32H7 devices

Reads the Keil .uvprojx file, extracts device name and memory layout,
and updates eide.yml with correct storageLayout for AC5, AC6, and GCC.

Usage:
    python fix_eide_h7.py <project_dir>

Example:
    python fix_eide_h7.py "C:\Users\lenovo\Desktop\PhaseShifter\MDK-ARM"
"""

import sys, os, re, yaml, glob

def parse_uvprojx(uvprojx_path):
    """Extract device name, pack ID, and memory regions from .uvprojx"""
    with open(uvprojx_path, 'r', encoding='utf-8') as f:
        content = f.read()

    device_match = re.search(r'<Device>(.+?)</Device>', content)
    pack_match = re.search(r'<PackID>(.+?)</PackID>', content)
    cpu_match = re.search(r'<Cpu>(.+?)</Cpu>', content, re.DOTALL)

    device_name = device_match.group(1) if device_match else None
    pack_id = pack_match.group(1) if pack_match else None

    memory_regions = []
    if cpu_match:
        cpu_str = cpu_match.group(1)
        # Parse IRAM(x-y), IROM(x-y), etc.
        ram_matches = re.findall(r'IRAM(\d*)\(0x([0-9A-Fa-f]+)-0x([0-9A-Fa-f]+)\)', cpu_str)
        rom_matches = re.findall(r'IROM(\d*)\(0x([0-9A-Fa-f]+)-0x([0-9A-Fa-f]+)\)', cpu_str)

        for idx, start, end in ram_matches:
            start_addr = int(start, 16)
            end_addr = int(end, 16)
            size = end_addr - start_addr + 1
            tag = f"IRAM{idx}" if idx else "IRAM1"
            memory_regions.append({"type": "RAM", "tag": tag, "start": f"0x{start_addr:08X}", "size": f"0x{size:08X}"})

        for idx, start, end in rom_matches:
            start_addr = int(start, 16)
            end_addr = int(end, 16)
            size = end_addr - start_addr + 1
            tag = f"IROM{idx}" if idx else "IROM1"
            memory_regions.append({"type": "ROM", "tag": tag, "start": f"0x{start_addr:08X}", "size": f"0x{size:08X}"})

    return device_name, pack_id, memory_regions


def generate_storage_layout_keil(memory_regions):
    """Generate AC5/AC6 storageLayout YAML structure from memory regions"""
    ram_regions = [r for r in memory_regions if r["type"] == "RAM"]
    rom_regions = [r for r in memory_regions if r["type"] == "ROM"]

    ram_layout = []
    # Placeholder RAM entries
    for i in range(3):
        ram_layout.append({
            "id": i + 1,
            "isChecked": False,
            "mem": {"size": "0x0", "startAddr": "0x0"},
            "noInit": False,
            "tag": "RAM"
        })
    # Real RAM regions
    for i, region in enumerate(ram_regions):
        ram_layout.append({
            "id": i + 1,
            "isChecked": True,
            "mem": {"size": region["size"], "startAddr": region["start"]},
            "noInit": False,
            "tag": "IRAM"
        })

    rom_layout = []
    # Placeholder ROM entries
    for i in range(3):
        rom_layout.append({
            "id": i + 1,
            "isChecked": False,
            "isStartup": False,
            "mem": {"size": "0x0", "startAddr": "0x0"},
            "tag": "ROM"
        })
    # Real ROM regions
    for i, region in enumerate(rom_regions):
        rom_layout.append({
            "id": i + 1,
            "isChecked": True,
            "isStartup": (i == 0),
            "mem": {"size": region["size"], "startAddr": region["start"]},
            "tag": "IROM"
        })

    return {"RAM": ram_layout, "ROM": rom_layout}


def patch_eide_yml(eide_yml_path, device_name, pack_id, memory_regions):
    """Update eide.yml with correct device info and storage layouts"""
    with open(eide_yml_path, 'r', encoding='utf-8') as f:
        config = yaml.safe_load(f)

    # Update device name and pack
    if device_name:
        config["deviceName"] = device_name
        print(f"  deviceName: {device_name}")
    if pack_id:
        config["packDir"] = pack_id
        print(f"  packDir: {pack_id}")

    storage_layout = generate_storage_layout_keil(memory_regions)

    # Patch AC5
    if "targets" in config:
        for target_name, target_config in config["targets"].items():
            tcm = target_config.get("toolchainConfigMap", {})

            for tc in ["AC5", "AC6"]:
                if tc in tcm:
                    tcm[tc]["storageLayout"] = storage_layout
                    # Ensure scatter file is disabled so storageLayout is used
                    tcm[tc]["useCustomScatterFile"] = False
                    print(f"  Updated {tc} storageLayout")

            # GCC: just set basic memory, no complex layout
            if "GCC" in tcm:
                ram_regions = [r for r in memory_regions if r["type"] == "RAM"]
                rom_regions = [r for r in memory_regions if r["type"] == "ROM"]
                tcm["GCC"]["storageLayout"] = {
                    "RAM": [{"id": i+1, "isChecked": True, "mem": {"size": r["size"], "startAddr": r["start"]}, "noInit": False, "tag": r["tag"]}
                            for i, r in enumerate(ram_regions)],
                    "ROM": [{"id": i+1, "isChecked": True, "isStartup": (i==0), "mem": {"size": r["size"], "startAddr": r["start"]}, "tag": r["tag"]}
                            for i, r in enumerate(rom_regions)]
                }
                print(f"  Updated GCC storageLayout")

    # Write back
    with open(eide_yml_path, 'w', encoding='utf-8') as f:
        yaml.dump(config, f, default_flow_style=False, allow_unicode=True, sort_keys=False)

    print(f"  Wrote: {eide_yml_path}")


def main():
    if len(sys.argv) < 2:
        # Try to auto-detect
        cwd = os.getcwd()
        uvprojx_files = glob.glob(os.path.join(cwd, "*.uvprojx"))
        if not uvprojx_files:
            print("Usage: fix_eide_h7.py <project_dir>")
            print("Or run from MDK-ARM directory containing .uvprojx")
            sys.exit(1)
        project_dir = cwd
    else:
        project_dir = sys.argv[1]

    # Find .uvprojx
    uvprojx_files = glob.glob(os.path.join(project_dir, "*.uvprojx"))
    if not uvprojx_files:
        print(f"ERROR: No .uvprojx found in {project_dir}")
        sys.exit(1)

    uvprojx_path = uvprojx_files[0]
    print(f"Reading: {uvprojx_path}")

    device_name, pack_id, memory_regions = parse_uvprojx(uvprojx_path)

    if not device_name:
        print("ERROR: Could not parse <Device> from .uvprojx")
        sys.exit(1)
    if not memory_regions:
        print("ERROR: Could not parse memory regions from <Cpu>")
        sys.exit(1)

    print(f"\nDevice: {device_name}")
    print(f"Pack: {pack_id}")
    print("Memory regions:")
    for region in memory_regions:
        print(f"  {region['tag']}: {region['start']} - {region['start']} (+{region['size']}) [{region['type']}]")

    # Find eide.yml
    eide_yml_path = os.path.join(project_dir, ".eide", "eide.yml")
    if not os.path.exists(eide_yml_path):
        print(f"\nERROR: eide.yml not found at {eide_yml_path}")
        sys.exit(1)

    print(f"\nPatching: {eide_yml_path}")
    patch_eide_yml(eide_yml_path, device_name, pack_id, memory_regions)

    print("\nDone! Storage layouts updated for AC5/AC6/GCC.")


if __name__ == "__main__":
    main()
