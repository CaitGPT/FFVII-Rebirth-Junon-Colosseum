"""foyer.lua's whole-game searches stay bounded while the player stays in the foyer (1.2.5).

Up to 1.2.4 a lever that never turned up meant two FindAllOf every 30 s, and a spawn-fit path that kept missing
meant one every 5 s, for as long as the player stayed (100-200 ms of game thread each)."""
import pytest

from lua_stubs import PATHS_STUB
from test_board_mesh_request import HARNESS, SCRIPTS

lupa = pytest.importorskip('lupa')


def stay(seconds, leave_at=None):
    lua = lupa.LuaRuntime(unpack_returned_tuples=True)
    lua.execute(PATHS_STUB)
    lua.globals().foyer_chunk = lua.eval('load')((SCRIPTS / 'foyer.lua').read_text())
    lua.execute('clock = 1000; os.time = function() return clock end')
    lua.execute(HARNESS.replace('local pawn = ', 'pawn = '), True, True, None)  # the test moves the player
    lua.execute('''
        package.loaded.paths.flag = function() return false end  -- no diagnostic switch files (release-like)
        searched = {}
        FindAllOf = function(class) searched[class] = (searched[class] or 0) + 1; return {} end
        local plain = StaticFindObject
        StaticFindObject = function(path)  -- the spawn-fit paths never resolve
            if path:find('UCBattle_TerritoryCmnActor', 1, true) then return {IsValid=function() return false end} end
            return plain(path)
        end
        home = pawn.K2_GetActorLocation
    ''')
    g = lua.globals()
    for t in range(seconds):
        if leave_at is not None and t == leave_at:
            lua.execute('pawn.K2_GetActorLocation = function() return {X=0, Y=0, Z=0} end')
        if leave_at is not None and t == leave_at + 2:
            lua.execute('pawn.K2_GetActorLocation = home')
        lua.execute(f'clock = {1000 + t}')
        g.run_tick()
    return {k: v for k, v in g.searched.items()}


def test_ten_minutes_in_the_foyer_make_a_bounded_number_of_searches():
    searched = stay(600)
    assert searched.get('SampleLeverHWall00_C') == 3 and searched.get('BG9030_00_LeverHWall_Standard_C') == 3
    assert searched.get('EndFieldEnemyTerritoryServerBuildActor', 0) + searched.get('EndFieldEnemyTerritoryActor', 0) == 3


def test_a_new_visit_may_scan_for_the_lever_again():
    searched = stay(300, leave_at=150)
    assert searched.get('SampleLeverHWall00_C') == 6
