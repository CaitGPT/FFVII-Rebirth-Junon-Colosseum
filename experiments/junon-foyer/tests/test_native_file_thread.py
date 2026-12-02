"""The helper's file work runs on its own thread, not the game thread (2026-11-19).

Measured on the owner's PC with the game and OBS running: writing and renaming a
one-line file took over 16 ms one time in ten and up to ~100 ms; a stat up to
69 ms. The helper rewrote junon-loader.txt five times a second and stat'ed its
two request files five times a second at game-thread safe points, everywhere in
the game. These tests keep that work on Files' thread."""
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
MAIN = (ROOT / 'native/src/main.cpp').read_text()


def namespace(name):
    start = MAIN.index('    namespace ' + name + '\n    {')
    return MAIN[start:MAIN.index('\n    }\n', start)]


def function(signature, indent=8):
    start = MAIN.index(signature)
    return MAIN[start:MAIN.index('\n' + ' ' * indent + '}\n', start)]


FILE_WORK = ('ofstream', 'ifstream', 'last_write_time', 'filesystem::exists', 'filesystem::rename',
             'filesystem::remove', 'DevFlag(')


def test_publishing_the_loader_state_only_samples_it():
    publish = function('void Publish(ULONGLONG now,bool busy)')
    for call in FILE_WORK:
        assert call not in publish, call
    assert 'Files::SetLoaderLine(' in publish
    assert 'now-publishedAt<200' in publish  # still sampled every 200 ms


def test_the_request_files_are_looked_at_by_the_file_thread():
    rounds = MAIN[MAIN.index('    namespace RoundShuffle\n    {'):]
    rounds_tick = rounds[rounds.index('        void Tick()'):]
    rounds_tick = rounds_tick[:rounds_tick.index('\n        }\n')]
    assert 'last_write_time' not in rounds_tick
    assert 'Files::Stamp(Files::roundsTicks,stamp)' in rounds_tick
    infusions = MAIN[MAIN.index('    namespace InfusionSkills\n    {'):]
    infusions_tick = infusions[infusions.index('        void Tick()'):]
    infusions_tick = infusions_tick[:infusions_tick.index('\n        }\n')]
    head = infusions_tick[:infusions_tick.index('if(fresh)')]
    assert 'last_write_time' not in head
    assert 'Files::Stamp(Files::infusionsTicks,t)' in head
    files = namespace('Files')
    assert 'Ticks(Shared("junon-rounds.req"))' in files
    assert 'Ticks(Shared("junon-infusions.req"))' in files


def test_the_probe_switch_is_looked_for_off_the_hot_path():
    probe = function('    void Probe(RC::Unreal::UFunction* function)', 4)
    assert 'DevFlag(' not in probe
    assert 'Files::probeOn.load(' in probe
    assert 'DevFlag("junon-probe.on")' in namespace('Files')


def test_the_file_thread_writes_only_new_samples_and_keeps_the_time_they_were_taken():
    files = namespace('Files')
    start = files[files.index('void Loop()'):files.index('void Start()')]
    # A stalled game thread must still look stale to the Lua: no sample, no write,
    # and the line carries the sample's own time, never the writer's.
    assert 'seq==writtenSeq) continue;' in start
    assert '" at="+std::to_string(at)' in start
    assert 'std::time(nullptr)' not in start
    # Unchanged lines are rewritten only on the heartbeat, well inside the Lua's 5 s staleness.
    heartbeat = int(re.search(r'constexpr ULONGLONG Heartbeat=(\d+);', files).group(1))
    assert heartbeat <= 2000
    assert 'body==written && now-wroteAt<Heartbeat' in start
    # Still atomic for the reader: a temporary file, then a rename.
    write = files[files.index('bool WriteLoader('):]
    assert write.index('temp') < write.index('filesystem::rename(temp,path,ec)')


def test_the_loader_file_is_replaced_in_one_step_and_a_failed_write_is_retried():
    # Review 2026-12-01: deleting junon-loader.txt before the rename left a gap in which the Lua's loader_idle found
    # no file and fell back to the level sweep that crashed twice on 2026-11-14. rename replaces the file itself
    # (MSVC: MoveFileExW with MOVEFILE_REPLACE_EXISTING).
    files = namespace('Files')
    write = files[files.index('bool WriteLoader('):files.index('std::atomic<bool> running')]
    assert 'filesystem::remove' not in write
    assert 'return !ec;' in write
    # A write that failed (the reader holding the file open makes the rename fail) is not recorded as written, so the
    # next pass writes the same sample again instead of waiting for the heartbeat.
    loop = files[files.index('void Loop()'):files.index('void Start()')]
    assert 'if(!WriteLoader(' in loop
    assert loop.index('if(!WriteLoader(') < loop.index('written=body; writtenSeq=seq; wroteAt=now;')


def test_the_file_thread_stops_with_the_mod_and_no_process_exit_destroys_it():
    # Live 2026-11-28 (the exporter): a global std::thread still joinable when exit() ran the DLL's static
    # destructors called std::terminate(). Files' thread lives on the heap; only the mod's destructor
    # (UE4SS's uninstall_mod) stops and joins it, and the loop checks the flag after every sleep.
    files = namespace('Files')
    assert 'std::thread* worker=nullptr;' in files
    assert 'worker=new std::thread(Loop);' in files
    assert '.detach()' not in files
    loop = files[files.index('void Loop()'):files.index('void Start()')]
    assert 'while(running.load(' in loop and 'for(;;)' not in loop
    stop = files[files.index('void Stop()'):]
    assert stop.index('running.store(false') < stop.index('worker->join();') < stop.index('delete worker;')
    assert '~JunonColosseumNative() override { Files::Stop(); }' in MAIN
    assert not re.search(r'^\s*(?:static\s+)?std::thread\s+\w+\s*[;{=(]', MAIN, re.MULTILINE)


def test_the_file_thread_starts_with_the_mod():
    init = function('        void on_unreal_init() override')
    assert 'Files::Start();' in init
    assert init.index('Files::Start();') < init.index('RegisterProcessEventPreCallback')


def test_no_periodic_safe_point_job_touches_the_disk_for_players():
    """ArenaReady runs four times a second everywhere; its file writes are Log (dev) only."""
    arena = namespace('ArenaReady')
    tick = arena[arena.index('        void Tick()'):]
    for call in ('ofstream', 'last_write_time', 'filesystem::exists'):
        assert call not in tick, call
