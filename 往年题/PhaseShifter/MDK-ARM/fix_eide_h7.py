import sys, os, re, yaml, glob, shutil

EIDE_EXT_DIR = os.path.join(os.environ.get('USERPROFILE', ''), '.vscode', 'extensions')


def find_eide_ext_js():
    """Find the EIDE extension.js path."""
    if not os.path.isdir(EIDE_EXT_DIR):
        return None
    for name in os.listdir(EIDE_EXT_DIR):
        if name.startswith('cl.eide-'):
            path = os.path.join(EIDE_EXT_DIR, name, 'dist', 'extension.js')
            if os.path.isfile(path):
                return path
    return None


def patch_eide_extension():
    ext_path = find_eide_ext_js()
    if not ext_path:
        print('ERROR: EIDE extension.js not found')
        return False

    with open(ext_path, 'r', encoding='utf-8', errors='replace') as f:
        content = f.read()

    if 'n.TargetCommonOption&&n.TargetCommonOption.Cpu' in content:
        print('EIDE extension.js already patched, skipping.')
        return True

    fallback = (
        'if(!t.storageLayout.RAM.some(function(r){return r.isChecked})'
        '&&!t.storageLayout.ROM.some(function(r){return r.isChecked})){'
        'try{var cs=n.TargetCommonOption&&n.TargetCommonOption.Cpu;'
        'if(cs){var ramR=[],romR=[],m,re=/IRAM\\d*\\(0x([0-9A-Fa-f]+)-0x([0-9A-Fa-f]+)\\)/g;'
        'while(m=re.exec(cs)){var st=parseInt(m[1],16),sz=parseInt(m[2],16)-st+1;'
        'ramR.push({start:"0x"+st.toString(16).toUpperCase(),'
        'size:"0x"+sz.toString(16).toUpperCase()})}'
        're=/IROM\\d*\\(0x([0-9A-Fa-f]+)-0x([0-9A-Fa-f]+)\\)/g;'
        'while(m=re.exec(cs)){var st=parseInt(m[1],16),sz=parseInt(m[2],16)-st+1;'
        'romR.push({start:"0x"+st.toString(16).toUpperCase(),'
        'size:"0x"+sz.toString(16).toUpperCase()})}'
        't.storageLayout.RAM=[];t.storageLayout.ROM=[];'
        'ramR.forEach(function(r,i){t.storageLayout.RAM.push({tag:"IRAM",id:i+1,'
        'mem:{startAddr:r.start,size:r.size},isChecked:!0,noInit:!1})});'
        'romR.forEach(function(r,i){t.storageLayout.ROM.push({tag:"IROM",id:i+1,'
        'mem:{startAddr:r.start,size:r.size},isChecked:!0,isStartup:0===i})})}'
        '}catch(e){}}'
    )

    marker = '}}ParseData(){'
    pos = content.find(marker)
    if pos < 0:
        print('ERROR: marker not found in extension.js')
        return False

    new_content = content[:pos + 2] + fallback + content[pos + 2:]

    bak_path = os.path.join(os.environ.get('TMP', 'C:\\tmp'), 'extension.js.bak')
    shutil.copy2(ext_path, bak_path)
    print('Backup saved to', bak_path)

    with open(ext_path, 'w', encoding='utf-8') as f:
        f.write(new_content)

    print('Patch applied at position', pos)
    print('Injected', len(fallback), 'chars of fallback code')
    return True


def parse_uvprojx(uvprojx_path):
    with open(uvprojx_path, 'r', encoding='utf-8') as f:
        content = f.read()
    device_name = re.search(r'<Device>(.+?)</Device>', content)
    pack_id = re.search(r'<PackID>(.+?)</PackID>', content)
    cpu_match = re.search(r'<Cpu>(.+?)</Cpu>', content, re.DOTALL)
    device_name = device_name.group(1) if device_name else None
    pack_id = pack_id.group(1) if pack_id else None
    memory_regions = []
    if cpu_match:
        cpu_str = cpu_match.group(1)
        for idx, start, end in re.findall(r'IRAM(\d*)\(0x([0-9A-Fa-f]+)-0x([0-9A-Fa-f]+)\)', cpu_str):
            s = int(start, 16); e = int(end, 16); sz = e - s + 1
            tag = 'IRAM' + (idx if idx else '1')
            memory_regions.append({'type': 'RAM', 'tag': tag, 'start': '0x{:08X}'.format(s), 'size': '0x{:08X}'.format(sz)})
        for idx, start, end in re.findall(r'IROM(\d*)\(0x([0-9A-Fa-f]+)-0x([0-9A-Fa-f]+)\)', cpu_str):
            s = int(start, 16); e = int(end, 16); sz = e - s + 1
            tag = 'IROM' + (idx if idx else '1')
            memory_regions.append({'type': 'ROM', 'tag': tag, 'start': '0x{:08X}'.format(s), 'size': '0x{:08X}'.format(sz)})
    return device_name, pack_id, memory_regions


def generate_storage_layout_keil(memory_regions):
    ram_regions = [r for r in memory_regions if r['type'] == 'RAM']
    rom_regions = [r for r in memory_regions if r['type'] == 'ROM']
    ram_layout = [{'id': i + 1, 'isChecked': False, 'mem': {'size': '0x0', 'startAddr': '0x0'}, 'noInit': False, 'tag': 'RAM'} for i in range(3)]
    ram_layout += [{'id': i + 1, 'isChecked': True, 'mem': {'size': r['size'], 'startAddr': r['start']}, 'noInit': False, 'tag': 'IRAM'} for i, r in enumerate(ram_regions)]
    rom_layout = [{'id': i + 1, 'isChecked': False, 'isStartup': False, 'mem': {'size': '0x0', 'startAddr': '0x0'}, 'tag': 'ROM'} for i in range(3)]
    rom_layout += [{'id': i + 1, 'isChecked': True, 'isStartup': (i == 0), 'mem': {'size': r['size'], 'startAddr': r['start']}, 'tag': 'IROM'} for i, r in enumerate(rom_regions)]
    return {'RAM': ram_layout, 'ROM': rom_layout}


def generate_storage_layout_gcc(memory_regions):
    ram_regions = [r for r in memory_regions if r['type'] == 'RAM']
    rom_regions = [r for r in memory_regions if r['type'] == 'ROM']
    ram_layout = [{'id': i + 1, 'isChecked': True, 'mem': {'size': r['size'], 'startAddr': r['start']}, 'noInit': False, 'tag': r['tag']} for i, r in enumerate(ram_regions)]
    rom_layout = [{'id': i + 1, 'isChecked': True, 'isStartup': (i == 0), 'mem': {'size': r['size'], 'startAddr': r['start']}, 'tag': r['tag']} for i, r in enumerate(rom_regions)]
    return {'RAM': ram_layout, 'ROM': rom_layout}


def patch_eide_yml(eide_yml_path, device_name, pack_id, memory_regions):
    with open(eide_yml_path, 'r', encoding='utf-8') as f:
        config = yaml.safe_load(f)
    config['deviceName'] = device_name
    config['packDir'] = pack_id
    storage_keil = generate_storage_layout_keil(memory_regions)
    storage_gcc = generate_storage_layout_gcc(memory_regions)
    for target_name, target_config in config.get('targets', {}).items():
        tcm = target_config.get('toolchainConfigMap', {})
        for tc in ['AC5', 'AC6']:
            if tc in tcm:
                tcm[tc]['storageLayout'] = storage_keil
                tcm[tc]['useCustomScatterFile'] = False
        if 'GCC' in tcm:
            tcm['GCC']['storageLayout'] = storage_gcc
    out_path = os.path.join(os.path.dirname(eide_yml_path), '..', 'eide_patched.yml')
    out_path = os.path.normpath(out_path)
    with open(out_path, 'w', encoding='utf-8') as f:
        yaml.dump(config, f, default_flow_style=False, allow_unicode=True, sort_keys=False)
    return out_path


def main():
    if len(sys.argv) >= 2 and sys.argv[1] == 'patch':
        print('=== Patching EIDE extension.js ===')
        if patch_eide_extension():
            print('\nDone! Restart VSCode for the change to take effect.')
        return 0

    if len(sys.argv) >= 2 and sys.argv[1] == 'fix':
        if len(sys.argv) >= 3:
            project_dir = sys.argv[2]
        else:
            project_dir = os.getcwd()
        uvprojx_files = glob.glob(os.path.join(project_dir, '*.uvprojx'))
        if not uvprojx_files:
            print('ERROR: No .uvprojx found in', project_dir)
            return 1
        uvprojx_path = uvprojx_files[0]
        print('Reading:', uvprojx_path)
        device_name, pack_id, memory_regions = parse_uvprojx(uvprojx_path)
        if not device_name or not memory_regions:
            print('ERROR: Could not parse .uvprojx')
            return 1
        print('Device:', device_name)
        print('Pack:', pack_id)
        print('Memory regions:')
        for region in memory_regions:
            print('  {}: {} (+{}) [{}]'.format(region['tag'], region['start'], region['size'], region['type']))
        eide_yml_path = os.path.join(project_dir, '.eide', 'eide.yml')
        if not os.path.exists(eide_yml_path):
            print('\nERROR: eide.yml not found. Import the project via EIDE first.')
            return 1
        out_path = patch_eide_yml(eide_yml_path, device_name, pack_id, memory_regions)
        print('\nDone!')
        print('Patched eide.yml written to:', out_path)
        print('\n>>> TO APPLY: Close VSCode, then copy eide_patched.yml over .eide/eide.yml')
        print('    (VSCode/EIDE locks the .eide directory while running)')
        return 0

    cwd = os.getcwd()
    uvprojx_files = glob.glob(os.path.join(cwd, '*.uvprojx'))
    if not uvprojx_files:
        print('Usage:')
        print('  fix_eide_h7.py patch          Patch EIDE extension (one-time)')
        print('  fix_eide_h7.py fix [dir]      Fix project eide.yml')
        print('  fix_eide_h7.py                Legacy auto-detect')
        return 1
    project_dir = cwd
    uvprojx_path = uvprojx_files[0]
    print('Reading:', uvprojx_path)
    device_name, pack_id, memory_regions = parse_uvprojx(uvprojx_path)
    if not device_name or not memory_regions:
        print('ERROR: Could not parse .uvprojx')
        return 1
    print('Device:', device_name)
    print('Pack:', pack_id)
    for region in memory_regions:
        print('  {}: {} (+{}) [{}]'.format(region['tag'], region['start'], region['size'], region['type']))
    eide_yml_path = os.path.join(project_dir, '.eide', 'eide.yml')
    if not os.path.exists(eide_yml_path):
        print('\nERROR: eide.yml not found.')
        return 1
    out_path = patch_eide_yml(eide_yml_path, device_name, pack_id, memory_regions)
    print('\nDone!')
    print('Patched eide.yml written to:', out_path)
    print('\n>>> TO APPLY: Close VSCode, then copy eide_patched.yml over .eide/eide.yml')
    return 0


if __name__ == '__main__':
    sys.exit(main())
