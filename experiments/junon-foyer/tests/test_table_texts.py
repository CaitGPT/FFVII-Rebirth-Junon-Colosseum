"""Japanese for our tables' words that the game shows itself (1.2.6): the guards' wheel, the leave prompt, the
Invitation, the map name.

The guards' question and their "No." are the game's own Resident keys in the table (every language has them); the
rest stay English in the tables and table_texts.lua replaces them on the game's own widgets, in Japanese only.
"""
import json
from pathlib import Path

from lupa import LuaRuntime

from test_japanese import texts_runtime, SCRIPTS, ROOT
import test_branding_rows

ARENA = json.loads((ROOT / 'data/junon-arena.json').read_text(encoding='utf-8'))

# Added to the loaded Item table by the helper (native/src/memory_rows.hpp), not in the archive.
MEMORY = {r['name']: r['set'] for t in json.loads((ROOT / 'data/memory-rows.json').read_text(encoding='utf-8'))['tables'] for r in t['rows']}


def rows(asset):
    return {r['name']: r['set'] for t in ARENA['tables'] if t['asset'] == asset for r in t['rows']}


def test_the_guards_question_and_no_are_the_games_resident_keys():
    """1.2.5 had literal "What do you want?" and "Nothing". The keys are Resident (loaded everywhere), as the vanilla
    row it is cloned from uses ($minigame_mooglecapture_DoorOpen): game text 1.005, Resident table:
    $CARDG_QST_06_0100_0100_00_vin "Need something?" / なにか用か？, $level_cmn_sel_no_iya "No." / いや."""
    guard = rows('DataObject/Resident/PlannerEvent.uasset')['PV_Mod_JunonColosseum_Guard_0010']
    assert guard['TextID'] == '$CARDG_QST_06_0100_0100_00_vin'
    args = guard['CommandArgumentList_Array']
    assert args[4] == 'Show Colosseum Invitation' and args[5] == 'PV_Mod_JunonColosseum_Guard_0020'
    assert args[16] == '$level_cmn_sel_no_iya' and args[17] == 'PV_Mod_JunonColosseum_Guard_0040'
    text = json.dumps(ARENA)
    assert 'What do you want?' not in text and '"Nothing"' not in text


def test_the_table_words_match_the_tables():
    """texts.TABLE_WORDS's English is what the tables ship, or the swap would never match."""
    lua = texts_runtime('ja')
    words = {k: (v['en'], v['ja']) for k, v in lua.eval('texts.TABLE_WORDS').items()}
    item = MEMORY['key_Mod_JunonColosseumInvitation']
    planner = rows('DataObject/Resident/PlannerEvent.uasset')
    assert words['invitation_name'][0] == item['ItemNameLabel']
    assert words['invitation_detail'][0] == item['ItemDetailLabel']
    assert words['show_invitation'][0] == planner['PV_Mod_JunonColosseum_Guard_0010']['CommandArgumentList_Array'][4]
    assert words['leave_prompt'][0] == planner['PV_Mod_JunonColosseum_Exit_0010']['TextID']
    assert words['place_name'][0] == rows('DataObject/Resident/Hub.uasset')['Area_Mod_JunonColosseum']['HubNameText']
    assert words['place_name'][0] == rows('DataObject/Resident/MapIconInfo.uasset')['MapIcon_Mod_JunonColosseum']['InText']
    for en, ja in words.values():
        assert ja and not any(ord(ch) < 128 and ch.isalpha() for ch in ja), ja


def test_texts_replace_the_table_words_in_japanese_only():
    lua = texts_runtime('ja')
    r = lua.globals().texts.replacement
    assert r('Show Colosseum Invitation') == '招待状を見せる'
    assert r('Leave Junon Colosseum') == 'ジュノン・コロッセオを出ますか？'
    assert r('Junon Colosseum Invitation') == 'ジュノン・コロッセオ招待状'
    assert r('Junon Colosseum') == 'ジュノン・コロッセオ'
    names = lua.globals().texts.replace_names
    assert names('『Junon Colosseum』に移動しますか？') == '『ジュノン・コロッセオ』に移動しますか？'
    assert names('Junon Colosseum Invitationを手に入れた') == 'ジュノン・コロッセオ招待状を手に入れた'
    assert names('『カーム』に移動しますか？') is None
    lua.globals().use('en')
    assert r('Show Colosseum Invitation') is None
    assert names('Travel to Junon Colosseum?') is None


# -- table_texts.lua on fake widgets ---------------------------------------------------------------------------------

FAKES = '''
local function named(n) return function() return {ToString = function() return n end} end end
local KINDS = {}
StaticFindObject = function(path) return {IsValid = function() return true end, path = path} end
local function is_a(kinds) return function(_, c) return kinds[c.path] == true end end
local USER, PANEL, TEXT = '/Script/UMG.UserWidget', '/Script/UMG.PanelWidget', '/Script/EndGame.EndTextBlock'
reads = 0
function block(text)
    local b = {IsValid = function() return true end, IsA = is_a({[TEXT] = true}), text = text}
    function b:GetText() reads = reads + 1; local t = self.text; return {ToString = function() return t end} end
    function b:SetText(t) self.text = t end
    return b
end
function panel(children)
    return {IsValid = function() return true end, IsA = is_a({[PANEL] = true}),
        GetChildrenCount = function() return #children end, GetChildAt = function(_, i) return children[i + 1] end}
end
function user(class, root, extra)
    local kinds = {[USER] = true}
    if class then kinds[class] = true end
    local w = {IsValid = function() return true end, IsA = is_a(kinds),
        WidgetTree = {IsValid = function() return true end, RootWidget = root}}
    for k, v in pairs(extra or {}) do w[k] = v end
    return w
end
-- The guards' wheel (TalkMenu_00_C): Txt_Question and two answer cells, each with its Txt_00.
function guard_wheel()
    question = block('Need something?')        -- the game's key, already in the player's language
    show = block('Show Colosseum Invitation')
    no = block('No.')
    return user('/Script/EndGame.EndMenuDirectionalSelector',
        panel({question, user(nil, panel({show})), user(nil, panel({no}))}))
end
hooks = {}
RegisterHook = function(fn, pre, post) hooks[fn] = post end
table_texts = require('table_texts')
'''


def table_runtime(language='ja'):
    lua = texts_runtime(language)
    lua.execute(FAKES)
    lua.execute('texts.japanese()')  # the once-a-second tick asks (main.lua)
    return lua


def test_the_guards_wheel_and_the_leave_prompt_in_japanese():
    lua = table_runtime('ja')
    lua.execute('w = guard_wheel(); table_texts.on_widget(w)')
    assert lua.eval('show.text') == '招待状を見せる'
    assert lua.eval('question.text') == 'Need something?' and lua.eval('no.text') == 'No.'
    lua.execute('''
        prompt = block('Leave Junon Colosseum')
        exit = user('/Script/EndGame.EndMenuDirectionalSelector', panel({prompt, user(nil, panel({block('はい')}))}))
        table_texts.on_widget(exit)
    ''')
    assert lua.eval('prompt.text') == 'ジュノン・コロッセオを出ますか？'


def test_english_reads_and_changes_nothing():
    lua = table_runtime('en')
    lua.execute('reads = 0; w = guard_wheel(); table_texts.on_widget(w)')
    assert lua.eval('show.text') == 'Show Colosseum Invitation'
    assert lua.eval('reads') == 0


def test_nothing_before_the_game_has_answered():
    """The hooks fire from the title screen on: they only read an answer the tick has already had."""
    lua = texts_runtime('ja')
    lua.execute(FAKES)
    lua.execute('asked = {}; w = guard_wheel(); table_texts.on_widget(w)')
    assert lua.eval('show.text') == 'Show Colosseum Invitation'
    assert lua.eval('#asked') == 0


def test_other_widgets_are_not_walked():
    lua = table_runtime('ja')
    lua.execute('''
        reads = 0
        other = user('/Script/EndGame.EndColosseumMenu', panel({block('Show Colosseum Invitation')}))
        table_texts.on_widget(other)
    ''')
    assert lua.eval('reads') == 0


def test_the_place_name_inside_a_message_window_and_the_map_info():
    lua = table_runtime('ja')
    lua.execute('''
        ask = block('『Junon Colosseum』に移動しますか？')
        table_texts.on_widget(user('/Script/EndGame.EndMessageWindow', panel({ask, block('はい')})))
        info = block('Junon Colosseum')
        table_texts.on_widget(user('/Script/EndGame.EndAreaMapInfoWindow', panel({info})))
        tip = block('Junon Colosseum')
        table_texts.on_widget(user('/Script/EndGame.EndAreaMapToolTip', panel({tip, block('<button=triangle> Current location')})))
    ''')
    assert lua.eval('ask.text') == '『ジュノン・コロッセオ』に移動しますか？'
    assert lua.eval('info.text') == 'ジュノン・コロッセオ'
    assert lua.eval('tip.text') == 'ジュノン・コロッセオ'


def test_the_wheel_leaves_other_sentences_alone():
    """Names inside sentences only on message and map windows: a wheel is matched whole."""
    lua = table_runtime('ja')
    lua.execute('t = block("Junon Colosseum is open"); table_texts.on_widget(user("/Script/EndGame.EndMenuDirectionalSelector", panel({t})))')
    assert lua.eval('t.text') == 'Junon Colosseum is open'


def test_the_item_menu_row_and_detail():
    """The Items window (Item_C, an EndItemWindow): its list's row set-up and highlight calls."""
    lua = table_runtime('ja')
    lua.execute('''
        table_texts.register()
        name = block('Junon Colosseum Invitation')
        row = user(nil, panel({name, block('1')}))
        hooks['/Script/EndGame.EndItemWindow:OnItemListSetupItem']({get = function() return nil end}, {get = function() return row end}, {get = function() return 0 end})
        d_name = block('Junon Colosseum Invitation')
        d_text = block('An invitation earned by defeating Roche in Nibel. Grants access to the Junon Colosseum.')
        window = user('/Script/EndGame.EndItemWindow', panel({}), {EquipInfo = user(nil, panel({d_name, d_text}))})
        hooks['/Script/EndGame.EndItemWindow:OnItemListSelectedIndexChanged']({get = function() return window end}, {get = function() return 0 end})
    ''')
    assert lua.eval('name.text') == 'ジュノン・コロッセオ招待状'
    assert lua.eval('d_name.text') == 'ジュノン・コロッセオ招待状'
    assert lua.eval('d_text.text') == 'ニブルエリアでローチェを倒して手に入れた招待状です。ジュノン・コロッセオに入場できます。'


def test_the_item_menu_in_english_reads_nothing():
    lua = table_runtime('en')
    lua.execute('''
        table_texts.register()
        name = block('Junon Colosseum Invitation')
        hooks['/Script/EndGame.EndItemWindow:OnItemListSetupItem']({get = function() return nil end}, {get = function() return user(nil, panel({name})) end})
        window = user('/Script/EndGame.EndItemWindow', panel({}), {EquipInfo = user(nil, panel({block('Junon Colosseum Invitation')}))})
        hooks['/Script/EndGame.EndItemWindow:OnItemListSelectedIndexChanged']({get = function() return window end})
    ''')
    assert lua.eval('reads') == 0
    assert lua.eval('name.text') == 'Junon Colosseum Invitation'


def test_a_walk_is_bounded():
    lua = table_runtime('ja')
    lua.execute('''
        local kids = {}
        for i = 1, 1000 do kids[i] = block('Show Colosseum Invitation') end
        big = kids
        table_texts.on_widget(user('/Script/EndGame.EndMenuDirectionalSelector', panel(kids)))
        changed = 0
        for _, b in ipairs(big) do if b.text ~= 'Show Colosseum Invitation' then changed = changed + 1 end end
    ''')
    assert 0 < lua.eval('changed') < 400


def test_brandings_menu_hooks_hand_widgets_over():
    """branding.lua's hooks on every End menu's AddToViewportEx / PlayAnimationEx call table_texts.on_widget."""
    lua = test_branding_rows.load()
    lua.execute('''
        local texts = require('texts')
        texts.reset(function(key) if key == '$menu_pause_0007_0001' then return 'はい' end return key end)
        texts.japanese()
        local function named(n) return function() return {ToString = function() return n end} end end
        local TEXT = '/Script/EndGame.EndTextBlock'
        local function is_a(kinds) return function(_, c) return kinds[c.name] == true end end
        answer = {IsValid = function() return true end, IsA = is_a({[TEXT] = true}), GetFName = named('Txt_00'),
            text = 'Show Colosseum Invitation'}
        function answer:GetText() local t = self.text; return {ToString = function() return t end} end
        function answer:SetText(t) self.text = t end
        wheel = {IsValid = function() return true end, IsVisible = function() return true end,
            IsA = is_a({['/Script/UMG.UserWidget'] = true, ['/Script/EndGame.EndMenuDirectionalSelector'] = true}),
            GetFName = named('TalkMenu_00'), GetFullName = function() return 'TalkMenu_00_C /Engine/Transient.TalkMenu_00_C_1' end,
            WidgetTree = {IsValid = function() return true end, RootWidget = answer}}
        hooks['/Script/EndGame.EndUserWidget:PlayAnimationEx']({get = function() return wheel end})
    ''')
    assert lua.eval('answer.text') == '招待状を見せる'


MAP = '''
    loops, queued, searches = {}, {}, 0
    LoopAsync = function(ms, fn) loops[#loops + 1] = fn end
    ExecuteInGameThread = function(fn) queued[#queued + 1] = fn end
    FindAllOf = function() searches = searches + 1 end
    title = block('Junon Colosseum')
    shown = true
    tip = user('/Script/EndGame.EndAreaMapToolTip', panel({}),
        {IsVisible = function() return shown end, Txt_Title = title,
         GetFullName = function() return 'Map_Btn_00_C /Engine/Transient.GameEngine_1:EndGameInstance_2.Map_Btn_00' end})
    menu_open = true
    menu = user('/Script/EndGame.EndAreaMapMenu', panel({}), {TargetButton = tip, IsVisible = function() return menu_open end})
    table_texts.register()
    function call(fn) hooks['/Script/EndGame.EndAreaMapMenu:' .. fn]({get = function() return menu end}, {get = function() return 0 end}) end
'''


def test_the_area_maps_location_label():
    """Map_Btn_00's Txt_Title is set by the game's code: the area map menu's list calls hand over its TargetButton,
    then a 100 ms check while it shows; the 1 s tick starts the check again at the next opening."""
    lua = table_runtime('ja')
    lua.execute(MAP)
    lua.execute('''
        call('OnReportListSetupItem')
        first = title.text
        title.text = 'Junon Colosseum'          -- the highlight moved away and back
        loops[1](); queued[#queued]()
        second = title.text
        call('OnLeftMenuSelectedIndexChanged')  -- a move while the check runs: no second loop
        shown = false                           -- the label hides for a moment as the highlight moves
        loops[1](); queued[#queued]()
        moving = loops[1]()
        shown = true; title.text = 'Junon Colosseum'
        loops[1](); queued[#queued]()
        after_move = title.text
        loops_open = #loops
        shown = false; menu_open = false        -- the map closed
        loops[1](); queued[#queued]()
        ended = loops[1]()
        table_texts.tick()                      -- hidden: no new loop
        loops_closed = #loops
        shown = true; menu_open = true; title.text = 'Junon Colosseum'
        table_texts.tick()                      -- the map again: the kept label, a new loop
        third = title.text
    ''')
    assert lua.eval('first') == 'ジュノン・コロッセオ'
    assert lua.eval('second') == 'ジュノン・コロッセオ'
    assert lua.eval('moving') is False
    assert lua.eval('after_move') == 'ジュノン・コロッセオ'
    assert lua.eval('loops_open') == 1
    assert lua.eval('ended') is True
    assert lua.eval('loops_closed') == 1
    assert lua.eval('third') == 'ジュノン・コロッセオ'
    assert lua.eval('#loops') == 2
    assert lua.eval('searches') == 0


def test_the_area_maps_label_in_english_reads_nothing():
    lua = table_runtime('en')
    lua.execute(MAP)
    lua.execute("reads = 0; call('OnReportListSetupItem'); call('OnLeftMenuSelectedIndexChanged'); table_texts.tick()")
    assert lua.eval('reads') == 0
    assert lua.eval('#loops') == 0
    assert lua.eval('title.text') == 'Junon Colosseum'


GUARDS = '''
    loops, queued, searches, asked = {}, {}, 0, 0
    LoopAsync = function(ms, fn) loops[#loops + 1] = fn end
    ExecuteInGameThread = function(fn) queued[#queued + 1] = fn end
    FName = function(s) return s end
    talking = false
    local find = StaticFindObject
    StaticFindObject = function(path)
        if path == '/Script/EndGame.Default__EndTalkAPI' then
            return {IsValid = function() return true end,
                IsPlannerEventRunning = function(_, id) asked = asked + 1; return talking and id == 'PV_Mod_JunonColosseum_Guard' end}
        end
        return find(path)
    end
    wheel = guard_wheel()
    wheel.IsVisible = function() return talking end
    wheel.GetFullName = function() return 'TalkMenu_00_C /Engine/Transient.GameEngine_1:EndGameInstance_2.TalkMenu_00_C_3' end
    FindAllOf = function(class) searches = searches + 1; if class == 'TalkMenu_00_C' then return {wheel} end end
    at = {X = -63516, Y = 97146}
    pawn = {IsValid = function() return true end, K2_GetActorLocation = function() return at end}
    function step() loops[#loops](); local q = queued[#queued]; queued[#queued] = nil; if q then q() end end
'''


def test_the_guards_wheel_near_the_checkpoint():
    """No call a hook sees shows the wheel: near the gate, a 100 ms check asks whether our guard conversation runs and
    gives the wheel our words; found once, kept; the watch ends when the player walks away."""
    lua = table_runtime('ja')
    lua.execute(GUARDS)
    lua.execute('''
        table_texts.tick(pawn)
        step()                                   -- near, no conversation: nothing searched
        before = searches
        talking = true
        step()
        first = show.text
        show.text = 'Show Colosseum Invitation'  -- the next conversation sets it again
        step()
        second = show.text
        at = {X = 0, Y = 0}                      -- walked away
        step()
        ended = loops[#loops]()
        table_texts.tick(pawn)                   -- far: no new watch
    ''')
    assert lua.eval('before') == 0
    assert lua.eval('first') == '招待状を見せる'
    assert lua.eval('second') == '招待状を見せる'
    assert lua.eval('searches') == 1
    assert lua.eval('ended') is True
    assert lua.eval('#loops') == 1


def test_the_guards_wheel_in_english_asks_nothing():
    lua = table_runtime('en')
    lua.execute(GUARDS)
    lua.execute("talking = true; table_texts.tick(pawn)")
    assert lua.eval('#loops') == 0 and lua.eval('asked') == 0 and lua.eval('searches') == 0
    assert lua.eval('show.text') == 'Show Colosseum Invitation'
