"""branding.lua's 50 ms backup loop queues game-thread work only while a colosseum menu is showing in Junon, only
when a pass is due, and never a second call while one is waiting.

Crash triage 2026-12-02: 1.2.2's loop queued an ExecuteInGameThread every 50 ms everywhere (about 20 of the rig's
32 a second in the Lifeclinger fight, ~500 left to drain after a 20 s load); the crashes die in that drain."""
from pathlib import Path

from lupa import LuaRuntime

from lua_stubs import PATHS_STUB

SCRIPT = Path(__file__).resolve().parents[1] / 'ue4ss/JunonColosseum/Scripts/branding.lua'

SETUP = PATHS_STUB + '''
io.open = function() return nil end
queued = 0
ExecuteInGameThread = function(f) queued = queued + 1; f() end
ExecuteWithDelay = function(ms, f) end
RegisterHook = function() end
notify = {}
NotifyOnNewObject = function(class, f) notify[class] = f end
LoopAsync = function(ms, f) loop_ms, loop = ms, f end
StaticFindObject = function(path) return {path = path, IsValid = function() return true end} end
FindAllOf = function() return nil end
LoadAsset = function() return nil end
pawn_at = {X = 0, Y = 0}
package.preload.UEHelpers = function()
    return {GetPlayer = function()
        return {IsValid = function() return true end, K2_GetActorLocation = function() return pawn_at end}
    end}
end
-- A colosseum menu whose tree is one widget named LogoSet (enough to adopt it).
function make_menu(visible)
    return {
        IsValid = function() return true end,
        IsA = function() return false end,
        GetFullName = function() return 'VR_Top_C /Engine/Transient.Menu' end,
        GetFName = function() return {ToString = function() return 'LogoSet' end} end,
        visible = visible,
        IsVisible = function(self) return self.visible end,
        SetVisibility = function() end,
    }
end
'''


def load():
    lua = LuaRuntime(unpack_returned_tuples=True)
    # branding.lua requires texts.lua (and game_lang.lua, buffwheel_data.lua) beside it.
    lua.globals().package.path = (SCRIPT.parent / '?.lua').as_posix() + ';' + lua.globals().package.path
    lua.execute(SETUP)
    branding = lua.execute(f"return dofile([[{SCRIPT.as_posix()}]])")
    branding.register()
    g = lua.globals()
    assert g.loop_ms == 50
    return lua, branding, g


def passes(lua, g, n=8):
    lua.execute('queued = 0')
    for _ in range(n):
        g.loop()
    return g.queued


def test_outside_junon_the_loop_queues_nothing():
    lua, branding, g = load()
    g.notify['/Script/EndGame.EndColosseumMenu'](lua.eval('make_menu(false)'))  # a menu known, e.g. Gold Saucer's
    lua.execute('pawn_at = {X = 0, Y = 0}')
    branding.tick()
    assert passes(lua, g) == 0


def test_in_junon_with_no_menu_known_the_loop_queues_nothing():
    lua, branding, g = load()
    lua.execute('pawn_at = {X = -123780, Y = 28675}')
    branding.tick()
    assert passes(lua, g) == 0


def in_junon_with_menu(lua, branding, g, visible):
    lua.execute('pawn_at = {X = -123780, Y = 28675}')
    branding.tick()
    menu = lua.eval(f'make_menu({str(visible).lower()})')
    g.notify['/Script/EndGame.EndColosseumMenu'](menu)  # adopted (and shown, when visible)
    branding.tick()
    return menu


def test_in_junon_with_a_closed_menu_the_loop_queues_nothing():
    lua, branding, g = load()
    in_junon_with_menu(lua, branding, g, visible=False)
    assert passes(lua, g, 40) == 0


def test_with_a_menu_open_it_queues_only_due_passes_then_stops_when_it_closes():
    lua, branding, g = load()
    menu = in_junon_with_menu(lua, branding, g, visible=True)
    n = passes(lua, g, 40)
    assert 10 <= n <= 13  # every fourth pass (the 200 ms re-check), plus the 1 s/3 s passes if one falls due
    menu.visible = False
    branding.tick()  # the one-second tick notices the closed menu
    assert passes(lua, g, 40) == 0
    lua.execute('pawn_at = {X = 0, Y = 0}')
    branding.tick()
    menu.visible = True
    assert passes(lua, g, 40) == 0  # outside Junon nothing, even with the menu showing


def test_never_a_second_call_while_one_is_waiting():
    lua, branding, g = load()
    in_junon_with_menu(lua, branding, g, visible=True)
    # A load holds the game thread: queued calls don't run yet.
    lua.execute('held = {}; ExecuteInGameThread = function(f) queued = queued + 1; held[#held + 1] = f end')
    assert passes(lua, g, 400) == 1  # 20 s of passes, one call waiting
    lua.execute('held[1]()')  # the game thread drains it
    assert passes(lua, g, 8) == 1  # the loop goes on, still one at a time
