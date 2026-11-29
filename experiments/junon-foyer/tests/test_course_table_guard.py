"""The board stays closed when our courses are missing from the loaded Colosseum table.

Live 2026-11-28 and 29: with Simulator Upgrade's standard archive (SimulatorUpgrade_9200_P, built on the
game's own tables) installed beside ours, a press on the board went straight to a black "Get Ready" and
the game stopped. The helper had reported "lists=0" for every draw: none of our courses was in the table.
"""
from pathlib import Path

from lupa import LuaRuntime

ROOT = Path(__file__).resolve().parents[1]
SCRIPTS = ROOT / 'ue4ss/JunonColosseum/Scripts'
OK = 'applied ok=14 bad=0 lists=14 unknown_names=0\n'
MISSING = 'applied ok=0 bad=14 lists=0 unknown_names=0\n'


def game(tmp_path, ue4ss='End/Binaries/Win64/ue4ss/Mods'):
    mod = tmp_path / ue4ss / 'JunonColosseum'
    mod.mkdir(parents=True)
    (tmp_path / 'End/Content/Paks/~mods').mkdir(parents=True)
    return mod


def load(mod):
    lua = LuaRuntime(unpack_returned_tuples=True)
    lua.globals().MOD = str(mod).replace('\\', '/') + '/'
    lua.execute('package.preload.paths = function() return {mod = MOD} end')
    return lua.execute((SCRIPTS / 'compat.lua').read_text())


def append(mod, text):
    with open(mod / 'junon-rounds.ack', 'a', encoding='ascii', newline='\n') as f:
        f.write(text)


def test_unknown_until_the_helper_answers_this_session(tmp_path):
    mod = game(tmp_path)
    append(mod, MISSING * 3)  # an earlier session's answers don't count
    compat = load(mod)
    assert compat.read_courses() == 'unknown'
    append(mod, 'table_not_loaded\n')
    assert compat.read_courses() == 'unknown'
    append(mod, OK)
    assert compat.read_courses() == 'present'


def test_missing_when_no_course_list_is_found(tmp_path):
    mod = game(tmp_path)
    append(mod, OK * 5)
    compat = load(mod)
    append(mod, 'unknown_name terVR_COL30_MIX_GOLDA_10_020_EXTRA_10_040 raw=0 back=\n'
                'applied ok=0 bad=14 lists=0 unknown_names=16\n')
    assert compat.read_courses() == 'missing'
    append(mod, OK)  # decided once a session: the tables don't change
    assert compat.read_courses() == 'missing'


def test_no_helper_no_verdict(tmp_path):
    compat = load(game(tmp_path))
    assert compat.read_courses() == 'unknown'


def test_emptied_ack_is_read_from_the_start(tmp_path):
    mod = game(tmp_path)
    append(mod, OK * 40)
    compat = load(mod)
    (mod / 'junon-rounds.ack').write_text(MISSING)
    assert compat.read_courses() == 'missing'


def test_message_names_simulator_upgrades_compat_files(tmp_path):
    for ue4ss in ('End/Binaries/Win64/ue4ss/Mods', 'End/Binaries/Win64/Mods'):
        root = tmp_path / ue4ss.replace('/', '_')
        mod = game(root, ue4ss)
        compat = load(mod)
        assert 'Simulator Upgrade' not in compat.courses_message()
        (root / 'End/Content/Paks/~mods/SimulatorUpgrade_9200_P.utoc').write_bytes(b'')
        text = compat.courses_message()
        assert 'SimulatorUpgrade_JunonCompat_9200_P' in text and 'instead of SimulatorUpgrade_9200_P' in text


def test_the_compat_archive_is_no_conflict(tmp_path):
    mod = game(tmp_path)
    (tmp_path / 'End/Content/Paks/~mods/SimulatorUpgrade_JunonCompat_9200_P.utoc').write_bytes(b'')
    assert load(mod).conflict() is None


def test_foyer_withholds_the_check_point_when_missing():
    text = (SCRIPTS / 'foyer.lua').read_text()
    guard = text.index("compat.read_courses()=='missing'")
    assert guard < text.index('spawn_point(pawn)\n        if valid(point)')
    assert 'K2_DestroyActor();point=nil' in text[guard:guard + 200]
