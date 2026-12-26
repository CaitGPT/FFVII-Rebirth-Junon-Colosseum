"""Read the game's own load records of the packages our archive replaces (issue 902).

    python tools/read_store_records.py <paks folder> <retoc.exe> <table-store.json> [<path>=<package id> ...]

Refreshes every package listed in the file from the game's container headers, and adds the ones given (the build
names a package that has no record, with its id). RawContainerPack.cs repeats these records for our copies. Reads the
game's files only."""
import glob
import json
import os
import struct
import subprocess
import sys

HEADER_CHUNK = 10   # EIoChunkType of a container header, the last byte of the 12-byte chunk id


def store_entries(header):
    """{package id: (size, exports, bundles, load order, import count)} of one container header."""
    packages, _ = struct.unpack_from('<II', header, 8)       # after the container id
    at = 16
    for _ in range(2):                                       # the name map and its hashes, as byte arrays
        at += 4 + struct.unpack_from('<I', header, at)[0]
    ids, = struct.unpack_from('<I', header, at)
    at += 4
    if ids != packages:
        raise ValueError('not the container header layout expected')
    keys = struct.unpack_from(f'<{ids}Q', header, at)
    at += 8 * ids
    size, = struct.unpack_from('<I', header, at)
    at += 4
    if size < 32 * ids or at + size > len(header):
        raise ValueError('not the store entry layout expected')
    out = {}
    for i, key in enumerate(keys):
        bytes_, exports, bundles, order, _, imports, _ = struct.unpack_from('<QiiIiII', header, at + 32 * i)
        out[key] = (bytes_, exports, bundles, order, imports)
    return out


def game_records(paks, retoc):
    out = {}
    for toc in sorted(glob.glob(os.path.join(paks, 'pakchunk*.utoc'))):
        with open(toc, 'rb') as f:
            head = f.read(144)
        container, = struct.unpack_from('<Q', head, 56)
        chunk = struct.pack('<Q', container).hex() + '%08x' % HEADER_CHUNK
        run = subprocess.run([retoc, 'get', toc, chunk], capture_output=True)
        if run.returncode == 0:
            for key, record in store_entries(run.stdout).items():
                if out.setdefault(key, record) != record:
                    raise SystemExit(f'{key:016x}: two different records')
    return out


def main():
    paks, retoc, path, *added = sys.argv[1:]
    with open(path, encoding='utf-8') as f:
        doc = json.load(f)
    wanted = {name: int(p['package_id'], 16) for name, p in doc['packages'].items()}
    for pair in added:
        name, _, key = pair.rpartition('=')
        wanted[name] = int(key, 16)
    records = game_records(paks, retoc)
    packages = {}
    for name, key in sorted(wanted.items()):
        if key not in records:
            raise SystemExit(f'{name} ({key:016x}): the game has no such package')
        size, exports, bundles, order, imports = records[key]
        if imports:
            raise SystemExit(f'{name}: imports other packages, which RawContainerPack.cs does not repeat')
        packages[name] = {'package_id': f'{key:016x}', 'export_count': exports, 'export_bundle_count': bundles,
                          'load_order': order, 'size_flags': size >> 62}
    doc['packages'] = packages
    with open(path, 'w', encoding='utf-8', newline='\n') as f:
        f.write(json.dumps(doc, indent=1) + '\n')
    print(f'{len(packages)} records')


if __name__ == '__main__':
    main()
