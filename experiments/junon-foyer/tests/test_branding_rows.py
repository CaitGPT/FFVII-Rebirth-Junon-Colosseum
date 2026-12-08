"""branding.lua styles each course row as the list sets it up (OnCourseMenuSetupItem), not only the rows it finds when
the menu opens.

Live 2026-12-01 (owner's screenshot): 4-10 locked course rows kept the light Gold Saucer look, in 1.2.2 and the perf
branch alike. The list builds rows during the menu's intro animation, and branding collected rows only at opening, 1 s
and 3 s later (FindAllOf VR_ListItem_C).
"""
from pathlib import Path

from lupa import LuaRuntime

SCRIPTS = Path(__file__).resolve().parents[1] / 'ue4ss/JunonColosseum/Scripts'

SETUP = '''
package.preload.paths = function()
    return {open = function() return nil end, telemetry = function() return nil end}
end
pawn_at = {X = -123780, Y = 28675}
package.preload.UEHelpers = function() return {GetPlayer = function()
    return {IsValid = function() return true end, K2_GetActorLocation = function() return pawn_at end}
end} end
local classes = {}
StaticFindObject = function(path)
    classes[path] = classes[path] or {IsValid = function() return true end, name = path}
    return classes[path]
end
rows_at_opening = {}
FindAllOf = function() return rows_at_opening end
LoopAsync = function() end
ExecuteInGameThread = function(fn) fn() end
ExecuteWithDelay = function() end
hooks = {}
RegisterHook = function(fn, pre, post) hooks[fn] = post end
NotifyOnNewObject = function(path, fn) end
local function is_a(kinds) return function(_, c) return kinds[c.name] == true end end
local function named(n) return function() return {ToString = function() return n end} end end
local USER, PANEL = '/Script/UMG.UserWidget', '/Script/UMG.PanelWidget'
local TEXT, IMAGE = '/Script/EndGame.EndTextBlock', '/Script/EndGame.EndImage'
local function panel(name, children)
    return {IsValid = function() return true end, IsA = is_a({[PANEL] = true}), GetFName = named(name),
        GetChildrenCount = function() return #children end, GetChildAt = function(_, i) return children[i + 1] end}
end
-- A locked course row as the game sets it up: dark name text, light row background.
function make_row(n)
    local name = {IsValid = function() return true end, IsA = is_a({[TEXT] = true}), GetFName = named('Txt_Name'),
        ColorAndOpacity = {SpecifiedColor = {R = 0.08, G = 0.08, B = 0.08, A = 1}}}
    function name:SetColorAndOpacity(c) self.ColorAndOpacity = c end
    local base = {IsValid = function() return true end, IsA = is_a({[IMAGE] = true}), GetFName = named('Base'),
        ColorAndOpacity = {R = 0.9, G = 0.9, B = 0.9, A = 0.9}, opacity = 1}
    function base:SetRenderOpacity(o) self.opacity = o end
    function base:SetColorAndOpacity(c) self.ColorAndOpacity = c end
    local row = {IsValid = function() return true end, IsA = is_a({[USER] = true}), GetFName = named('VR_ListItem_C_' .. n),
        GetFullName = function() return 'VR_ListItem_C /Engine/Transient.VR_ListItem_C_' .. n end,
        WidgetTree = {IsValid = function() return true end, RootWidget = panel('Root', {base, name})},
        text = name, base = base}
    return row
end
local title = {IsValid = function() return true end, IsA = is_a({[TEXT] = true}), GetFName = named('Txt_TitleColiseum'),
    SetText = function() end, ColorAndOpacity = {SpecifiedColor = {R = 1, G = 1, B = 1, A = 1}},
    SetColorAndOpacity = function() end}
menu = {IsValid = function() return true end, IsVisible = function() return true end,
    IsA = is_a({[USER] = true, ['/Script/EndGame.EndColosseumMenu'] = true}),
    GetFName = named('VR_Top_C_0'), GetFullName = function() return 'VR_Top_C /Engine/Transient.VR_Top_C_0' end,
    WidgetTree = {IsValid = function() return true end, RootWidget = title}}
local function param(v) return {get = function() return v end} end
function setup_item(row, i) hooks['/Script/EndGame.EndColosseumMenu:OnCourseMenuSetupItem'](param(menu), param(row), param(i)) end
function row_change() hooks['/Script/EndGame.EndColosseumMenu:OnCourseMenuSelectedIndexChanged'](param(menu), param(0)) end
'''


def load(junon=True):
    lua = LuaRuntime(unpack_returned_tuples=True)
    # branding.lua requires texts.lua (and game_lang.lua, buffwheel_data.lua) beside it.
    lua.globals().package.path = (SCRIPTS / '?.lua').as_posix() + ';' + lua.globals().package.path
    lua.execute(SETUP)
    if not junon:
        lua.execute('pawn_at = {X = 0, Y = 0}')
    branding = lua.execute((SCRIPTS / 'branding.lua').read_text(encoding='utf-8'))
    branding.register()
    lua.execute('local m = ...; m.tick()', branding)
    return lua


def styled(lua, row):
    c = lua.eval(f'{row}.text.ColorAndOpacity.SpecifiedColor')
    return abs(c.R - 0.86) < 0.01 and lua.eval(f'{row}.base.opacity') == 0.12


def test_a_row_built_after_the_menu_opened_is_styled_when_the_list_sets_it_up():
    lua = load()
    lua.execute('early = make_row(0); rows_at_opening = {early}')
    lua.execute('setup_item(early, 0)')  # the menu is adopted and opened on the first row
    assert styled(lua, 'early')

    lua.execute('late = make_row(1); setup_item(late, 1)')  # built during the intro animation
    assert styled(lua, 'late')


def test_a_late_row_is_restyled_after_an_animation_resets_it():
    lua = load()
    lua.execute('early = make_row(0); rows_at_opening = {early}; setup_item(early, 0)')
    lua.execute('late = make_row(1); setup_item(late, 1)')
    # The highlight animation puts the game's colours back on the row.
    lua.execute('late.text.ColorAndOpacity = {SpecifiedColor = {R = 0.08, G = 0.08, B = 0.08, A = 1}}; late.base.opacity = 1')
    lua.execute('row_change()')
    assert styled(lua, 'late')


def test_rows_are_not_styled_outside_junon():
    lua = load(junon=False)  # another colosseum's menu (Gold Saucer) keeps its own look
    lua.execute('other = make_row(0); rows_at_opening = {other}; setup_item(other, 0)')
    assert not styled(lua, 'other')
    assert lua.eval('other.base.opacity') == 1


def load_counting():
    """As load(), with a clock and a count of whole-game searches."""
    lua = LuaRuntime(unpack_returned_tuples=True)
    lua.globals().package.path = (SCRIPTS / '?.lua').as_posix() + ';' + lua.globals().package.path
    lua.execute(SETUP)
    lua.execute('''
        clock = 1000; os.time = function() return clock end
        searches = 0
        FindAllOf = function(class) searches = searches + 1; assert(class == 'VR_ListItem_C'); return rows_at_opening end
        notify = {}
        NotifyOnNewObject = function(path, fn) notify[#notify + 1] = fn end
    ''')
    branding = lua.execute((SCRIPTS / 'branding.lua').read_text(encoding='utf-8'))
    branding.register()
    lua.execute('local m = ...; branding = m; m.tick()', branding)
    return lua


def test_one_row_search_per_opening_and_none_in_the_later_passes():
    """1.2.5: the passes 1 s and 3 s after an opening reuse the rows found at the opening
    (up to 1.2.4 each searched every object again, 100-200 ms of game thread)."""
    lua = load_counting()
    lua.execute('early = make_row(0); rows_at_opening = {early}; setup_item(early, 0)')
    assert lua.eval('searches') == 1
    lua.execute('late = make_row(1); setup_item(late, 1)')  # built during the intro animation
    for t in (1001, 1002, 1003, 1004, 1005):
        lua.execute(f'clock = {t}; branding.tick()')
    assert lua.eval('searches') == 1
    # Both rows are still kept after the passes: an animation's reset is undone on a row change.
    lua.execute('late.base.opacity = 1; early.base.opacity = 1; row_change()')
    assert styled(lua, 'late') and styled(lua, 'early')
    # Closed and opened again: one more search.
    lua.execute('menu.IsVisible = function() return false end; clock = 1010; branding.tick()')
    lua.execute('menu.IsVisible = function() return true end; clock = 1011; branding.tick()')
    assert lua.eval('searches') == 2


def test_adopting_a_menu_that_is_still_building_searches_nothing():
    """Up to 1.2.4 each adopt attempt (every 50 ms for up to 3 s) searched for rows."""
    lua = load_counting()
    lua.execute('''
        local bare = {IsValid = function() return true end, IsVisible = function() return true end,
            IsA = function() return false end, GetFName = function() return {ToString = function() return 'Empty' end} end}
        half = {IsValid = function() return true end, IsVisible = function() return true end,
            IsA = menu.IsA, GetFName = menu.GetFName, GetFullName = function() return 'VR_Top_C /Engine/Transient.VR_Top_C_9' end,
            WidgetTree = {IsValid = function() return true end, RootWidget = bare}}
        for _, fn in ipairs(notify) do fn(half) end
    ''')
    assert lua.eval('searches') == 0
