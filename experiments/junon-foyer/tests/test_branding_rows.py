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
