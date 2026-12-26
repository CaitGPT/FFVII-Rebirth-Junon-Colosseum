"""Every package of the archive must be registered with the game's own load record (issue 902)."""
import json
import re
import struct
import sys
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import read_store_records  # noqa: E402


def records():
    return json.loads((ROOT / 'data/epic-1.005/table-store.json').read_text(encoding='utf-8'))


def test_every_table_we_replace_has_its_record():
    doc = records()
    assert doc['game_build'] == 'epic-1.005'
    spec = json.loads((ROOT / 'data/junon-arena.json').read_text(encoding='utf-8-sig'))
    assert {'End/Content/' + t['asset'] for t in spec['tables']} <= set(doc['packages'])
    assert len({p['package_id'] for p in doc['packages'].values()}) == len(doc['packages'])
    for name, p in doc['packages'].items():
        assert re.fullmatch('[0-9a-f]{16}', p['package_id']), name
        # RawContainerPack.cs writes the game's one-bundle layout; a table is its one export.
        assert p['export_bundle_count'] == 1 and (p['export_count'] == 1 or name.endswith('.umap')), name


def test_the_build_registers_every_package():
    build = (ROOT / 'Build-Foyer.ps1').read_text(encoding='utf-8-sig')
    assert "(Join-Path $storeFacts 'table-store.json') $raw $expectedPaths" in build
    assert 'packages: $expectedPaths' in build


def test_the_reader_takes_a_container_header_apart():
    def array(data, count=None):
        return struct.pack('<I', len(data) if count is None else count) + data
    entries = struct.pack('<QiiIiII', 1 << 62 | 655504, 1, 1, 7, -1, 0, 0) + struct.pack('<QiiIiII', 0, 3, 2, 9, -1, 0, 0)
    header = struct.pack('<QII', 5, 2, 0) + array(b'names') + array(b'hash') + array(struct.pack('<QQ', 11, 12), 2) + array(entries)
    assert read_store_records.store_entries(header) == {11: (1 << 62 | 655504, 1, 1, 7, 0), 12: (0, 3, 2, 9, 0)}
    with pytest.raises(ValueError):
        read_store_records.store_entries(struct.pack('<QII', 5, 3, 0) + header[16:])
