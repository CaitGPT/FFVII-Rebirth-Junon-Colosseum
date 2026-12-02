import shutil
from pathlib import Path

from lupa import LuaRuntime

SCRIPT = Path(__file__).resolve().parents[1] / 'ue4ss/JunonColosseum/Scripts/paths.lua'


def load(mod_dir):
    scripts = mod_dir / 'Scripts'
    scripts.mkdir(parents=True, exist_ok=True)
    shutil.copy(SCRIPT, scripts / 'paths.lua')
    lua = LuaRuntime(unpack_returned_tuples=True)
    return lua.execute(f"return dofile([[{(scripts / 'paths.lua').as_posix()}]])")


def test_a_release_writes_no_telemetry_and_shares_files_in_the_mod_folder(tmp_path):
    mod = tmp_path / 'Mods' / 'JunonColosseum'
    paths = load(mod)
    assert paths.dev is None and paths.telemetry('x.tsv') is None and paths.open('x.tsv', 'ab') is None
    assert Path(paths.shared('junon-rounds.req')) == mod / 'junon-rounds.req'


def test_a_development_install_names_its_telemetry_folder_in_dev_txt(tmp_path):
    mod = tmp_path / 'Mods' / 'JunonColosseum'
    telemetry = tmp_path / 'Telemetry'
    telemetry.mkdir()
    mod.mkdir(parents=True)
    (mod / 'dev.txt').write_text(str(telemetry) + '\n')
    paths = load(mod)
    paths.replace('probe.tsv', 'ok')
    assert (telemetry / 'probe.tsv').read_text() == 'ok'


def dev_install(tmp_path):
    mod = tmp_path / 'Mods' / 'JunonColosseum'
    telemetry = tmp_path / 'Telemetry'
    telemetry.mkdir()
    mod.mkdir(parents=True)
    (mod / 'dev.txt').write_text(str(telemetry) + '\n')
    lua = LuaRuntime(unpack_returned_tuples=True)
    scripts = mod / 'Scripts'
    scripts.mkdir()
    shutil.copy(SCRIPT, scripts / 'paths.lua')
    lua.execute('clock = 1000; os.time = function() return clock end')
    return lua, lua.execute(f"return dofile([[{(scripts / 'paths.lua').as_posix()}]])"), telemetry


def test_a_status_file_is_rewritten_only_when_it_changes_or_after_the_heartbeat(tmp_path):
    """2026-11-19: telemetry rewritten every second was game-thread file work."""
    lua, paths, _ = dev_install(tmp_path)
    first = '{"state":"outside_foyer","timestamp_utc":"2026-11-19T10:00:00Z"}'
    assert paths.unchanged('gate', first) is False  # first time: write
    lua.execute('clock = 1001')
    # Only the timestamp differs: no write.
    assert paths.unchanged('gate', first.replace('10:00:00', '10:00:01')) is True
    # A real change is written at once.
    assert paths.unchanged('gate', first.replace('outside_foyer', 'battle_hidden')) is False
    # Unchanged, but HEARTBEAT seconds since the last write: written again.
    lua.execute(f'clock = {1001 + paths.HEARTBEAT}')
    assert paths.unchanged('gate', first.replace('outside_foyer', 'battle_hidden')) is False
    # Keys are separate files.
    assert paths.unchanged('foyer', first) is False


def test_a_switch_file_is_looked_for_at_most_every_few_seconds(tmp_path):
    lua, paths, telemetry = dev_install(tmp_path)
    assert paths.flag('junon-kill.on') is False
    (telemetry / 'junon-kill.on').write_text('')
    assert paths.flag('junon-kill.on') is False  # the answer is reused
    lua.execute(f'clock = {1000 + paths.FLAG_SECONDS}')
    assert paths.flag('junon-kill.on') is True
    # A one-shot switch: removing it through paths forgets the answer at once.
    paths.remove('junon-kill.on')
    assert not (telemetry / 'junon-kill.on').exists()
    assert paths.flag('junon-kill.on') is False


def test_a_release_has_no_switches(tmp_path):
    paths = load(tmp_path / 'Mods' / 'JunonColosseum')
    assert paths.flag('junon-kill.on') is False
