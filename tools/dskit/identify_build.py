#!/usr/bin/env python3
"""Read-only Steam build identity. A different build requires re-pinning, never auto-pin."""
import re
import struct
from pathlib import Path
from common import OPENSTRAND_GAME_FILES, inventory, load_profile, parser, paths, run


def vdf(text):
    tokens = re.findall(r'"((?:\\.|[^"\\])*)"|([{}])|([^\s]+)',
                        re.sub(r'//[^\n]*', '', text))
    tokens = [a or b or c for a, b, c in tokens]
    def object_at(index, nested=False):
        result = {}
        while index < len(tokens):
            key = tokens[index]; index += 1
            if key == '}':
                if not nested:
                    raise ValueError('unexpected VDF closing brace')
                return result, index
            if key == '{' or index == len(tokens) or key in result:
                raise ValueError('invalid or duplicate VDF key: ' + key)
            value = tokens[index]; index += 1
            if value == '{':
                value, index = object_at(index, True)
            elif value == '}':
                raise ValueError('missing VDF value')
            result[key] = value
        if nested:
            raise ValueError('unterminated VDF object')
        return result, index
    return object_at(0)[0]


def pe_facts(path):
    data = Path(path).read_bytes()
    try:
        if data[:2] != b'MZ':
            raise ValueError('missing MZ signature')
        pe = struct.unpack_from('<I', data, 60)[0]
        if data[pe:pe+4] != b'PE\0\0':
            raise ValueError('missing PE signature')
        machine, count, timestamp = struct.unpack_from('<HHI', data, pe+4)
        optional_size = struct.unpack_from('<H', data, pe+20)[0]
        opt = pe+24
        if struct.unpack_from('<H', data, opt)[0] != 0x20b:
            raise ValueError('expected PE32+')
        subsystem = struct.unpack_from('<H', data, opt+68)[0]
        sections = []
        mappings = []
        for i in range(count):
            at = opt+optional_size+40*i
            name = data[at:at+8].rstrip(b'\0').decode('ascii')
            virtual_size, rva, raw_size, raw = struct.unpack_from('<IIII', data, at+8)
            sections.append([name, virtual_size, raw_size])
            mappings.append((rva, max(virtual_size, raw_size), raw))
        def offset(rva):
            for start, size, raw in mappings:
                if start <= rva < start+size:
                    return raw+rva-start
            raise ValueError('unmapped PE RVA')
        def cstring(at):
            end = data.index(b'\0', at)
            return data[at:end].decode('ascii')
        imports = []
        # Delay import descriptor, PE32+ image with RVA-based descriptors only.
        if optional_size >= 112+14*8:
            delay_rva, delay_size = struct.unpack_from('<II', data, opt+112+13*8)
            if delay_rva:
                at = offset(delay_rva)
                for descriptor in range(at, at+delay_size, 32):
                    fields = struct.unpack_from('<8I', data, descriptor)
                    if not any(fields):
                        break
                    if fields[0] != 1:
                        raise ValueError('unsupported VA delay descriptor')
                    thunk = offset(fields[4])
                    for i in range(len(data)//8):
                        entry = struct.unpack_from('<Q', data, thunk+8*i)[0]
                        if not entry:
                            break
                        if not entry & (1 << 63):
                            imports.append(cstring(offset(entry)+2))
        def version(key):
            marker = (key+'\0').encode('utf-16le')
            at = data.find(marker)
            if at < 0:
                return None
            at += len(marker)
            at = (at+3)//4*4
            chars = []
            while at+2 <= len(data):
                c = data[at:at+2].decode('utf-16le'); at += 2
                if c == '\0':
                    break
                chars.append(c)
            return ''.join(chars)
        return {'machine': machine, 'timestamp': timestamp, 'subsystem': subsystem,
                'sections': sections, 'file_version': version('FileVersion'),
                'product_version': version('ProductVersion'),
                'delay_imports': sorted(set(imports))}
    except (struct.error, IndexError, UnicodeError) as error:
        raise ValueError('malformed PE: ' + str(error)) from error


def identify(profile):
    errors = []
    install, _ = paths(profile)
    manifest = install.parents[1] / ('appmanifest_'+profile['manifest']['appid']+'.acf')
    try:
        app = vdf(manifest.read_text())['AppState']
        if not isinstance(app, dict):
            raise ValueError('AppState must be a VDF object')
        # Report updates separately, but still inspect every pinned fact below.
        updated = app.get('buildid') != profile['manifest']['buildid']
        for key, expected in profile['manifest'].items():
            if app.get(key) != expected:
                errors.append('manifest '+key+' mismatch')
        if app.get('installdir') != profile['install_dir']:
            errors.append('manifest installdir mismatch')
        if app.get('InstalledDepots') != profile['depots']:
            errors.append('installed depots mismatch')
        if app.get('SharedDepots', {}) != profile.get('shared_depots', {}):
            errors.append('shared depots mismatch')
        inv = inventory(install, hash_names=set(profile['files']), ignore=OPENSTRAND_GAME_FILES)
        if not inv['exists']:
            errors.append('missing install')
        if inv['directories'] != sorted(['.', *profile['directories']]):
            errors.append('directory set mismatch')
        if len(inv['files']) != profile['install_file_count']:
            errors.append('file count mismatch')
        if sum(f['size'] for f in inv['files']) != profile['install_size']:
            errors.append('install size mismatch')
        files = {f['path']: f for f in inv['files']}
        dlls = {n for n in files if '/' not in n and n.lower().endswith('.dll')}
        if dlls != {n for n in profile['files'] if n.lower().endswith('.dll')}:
            errors.append('root DLL set mismatch')
        for name, pin in profile['files'].items():
            actual = files.get(name)
            if actual is None:
                errors.append('missing '+name)
                continue
            for key in ('size', 'sha256'):
                if actual[key] != pin[key]:
                    errors.append(name+' '+key+' mismatch')
            try:
                facts = pe_facts(install/name)
                for key, expected in pin['pe'].items():
                    valid = (set(expected) <= set(facts[key]) if key == 'delay_imports'
                             else facts[key] == expected)
                    if not valid:
                        errors.append(name+' PE '+key+' mismatch')
            except ValueError as error:
                errors.append(name+': '+str(error))
        status = ('game updated, re-pin required' if updated else
                  'corrupt' if errors else 'pinned build verified')
        return {'ok': not errors, 'status': status, 'errors': errors,
                'buildid': app.get('buildid'), 'install': str(install)}
    except (OSError, ValueError, KeyError, TypeError) as error:
        return {'ok': False, 'status': 'corrupt', 'errors': errors+[str(error)]}


def main():
    args = parser(__doc__).parse_args()
    return identify(load_profile(args.profile))


if __name__ == '__main__':
    run(main)
