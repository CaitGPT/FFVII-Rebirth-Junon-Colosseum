"""Japanese (1.2.6): the mod's text follows the game's text language; English is unchanged.

The game is faked by its UEndMenuAPI:GetString: the language probe ($menu_pause_0007_0001, the Pause menu's Yes)
answers はい in Japanese and Yes in English, and the game's own words (statuses, accessories, materia, enemy names)
answer with their Japanese, as the game's text table does. A key the game does not know is echoed, as in the game.
"""
import json
import re
import sys
from pathlib import Path

import pytest
from lupa import LuaRuntime

ROOT = Path(__file__).resolve().parents[1]
SCRIPTS = ROOT / 'ue4ss/JunonColosseum/Scripts'
sys.path.insert(0, str(ROOT / 'tools'))

import apply_buff_wheel  # noqa: E402
import apply_difficulty  # noqa: E402
import apply_course_design  # noqa: E402

from test_buffwheel_lua import runtime as wheel_runtime  # noqa: E402
import test_branding_rows  # noqa: E402

BUFFS = json.loads((ROOT / 'data/buffs.json').read_text(encoding='utf-8'))
DESIGN = json.loads((ROOT / 'data/course-design.json').read_text(encoding='utf-8'))

PROBE = '$menu_pause_0007_0001'


def game_words():
    """The game's Japanese for every key the mod asks (the fallbacks in the data are the game's own words)."""
    words = {PROBE: 'はい'}
    for b in BUFFS['buffs']:
        if 'name_key' in b:
            words[b['name_key']] = b['name_ja']
    for c in DESIGN['courses']:
        if 'title_key' in c:
            words[c['title_key']] = c['title_ja']
    for m, info in DESIGN['approved_materia'].items():
        if 'name_ja' in info:
            words['$Item_' + m] = info['name_ja']
    words['$minigame_cardgame_cardbout_cannot_start_yes'] = 'ＯＫ'
    return words


def lua_table(words):
    return '{' + ', '.join(f'[{json.dumps(k)}] = {json.dumps(v, ensure_ascii=False)}' for k, v in words.items()) + '}'


def texts_runtime(language='ja', words=None):
    """texts.lua with a fake GetString: 'ja' (the game's Japanese), 'en' (Yes), or None (no answer yet)."""
    lua = LuaRuntime(unpack_returned_tuples=True)
    lua.globals().package.path = (SCRIPTS / '?.lua').as_posix() + ';' + lua.globals().package.path
    lua.execute(f'GAME = {lua_table(words if words is not None else game_words())}')
    lua.execute('''
        texts = require('texts')
        data = require('buffwheel_data')
        game_lang = require('game_lang')
        asked = {}
        function use(language)
            texts.reset(function(key)
                asked[#asked + 1] = key
                if language == nil then return nil end
                if language == 'en' then return key == '$menu_pause_0007_0001' and 'Yes' or key end
                return GAME[key] or key
            end)
        end
    ''')
    lua.globals().use(language)
    return lua


# -- The data and its generators ---------------------------------------------------------------------------------


def test_every_infusion_and_course_has_its_japanese():
    assert all('ja' in b for b in BUFFS['buffs'])
    assert all(c.get('title_ja') and c.get('flavor_ja') for c in DESIGN['courses'])
    for b in BUFFS['buffs']:
        label = apply_buff_wheel.ja_label(BUFFS, b)
        assert apply_buff_wheel.width(label) <= apply_buff_wheel.LABEL_MAX, label
        assert '{' not in label
    for c in DESIGN['courses']:
        assert apply_buff_wheel.width(apply_difficulty.ja_course_text(DESIGN, c)) <= apply_difficulty.COURSE_TEXT_MAX


def test_the_lua_data_holds_raw_utf8_and_no_json_escapes():
    """A Japanese title written as a JSON \\uXXXX escape is not valid Lua 5.4 (only \\u{XXXX} is)."""
    text = (SCRIPTS / 'buffwheel_data.lua').read_text(encoding='utf-8')
    assert '\\u' not in text
    assert 'title_ja = "警備兵"' in text
    assert 'name_ja = "ジャストガードきょうか"' in text


def test_lua_courses_writes_japanese_titles_as_utf8():
    design = json.loads(json.dumps(DESIGN))
    design['courses'][0]['title'] = '新入り'  # a Japanese title in the English field too
    round_data = json.loads(apply_course_design.ROUND_DATA.read_text(encoding='utf-8'))
    lines = apply_difficulty.lua_courses(design, round_data)
    assert '{title = "新入り",' in '\n'.join(lines)
    assert '\\u' not in '\n'.join(lines)


def test_labels_may_be_any_printable_text_and_japanese_is_measured_by_width():
    def design(**extra):
        d = json.loads(json.dumps(BUFFS))
        b = {'id': 'X', 'tier': 'rare', 'label': 'X', 'target': 'party', 'statuses': ['BSC_Haste']}
        b.update(extra)
        d['buffs'] = [b]
        d['per_offer'] = 1
        return d
    apply_buff_wheel.validate(design(label='Party equips Götterdämmerung'))   # Latin-1, as before
    apply_buff_wheel.validate(design(label='パーティをヘイスト状態にする'))      # was refused (Latin-1 only)
    apply_buff_wheel.validate(design(ja='パーティを{name}状態にする', name_key='$status_icon_name_011',
                                     name_ja='ヘイスト'))
    for bad in (dict(label='tab\there'),                                       # not one printable line
                dict(ja='{name}', name_key='$k'),                              # name_key without name_ja
                dict(ja='パーティ', name_key='$k', name_ja='x'),                # a name with nowhere to go
                dict(ja='あ' * 22),                                             # 6 + 44 columns: too wide
                dict(name_ja='x', name_key='$k')):                             # a name without ja
        with pytest.raises(ValueError):
            apply_buff_wheel.validate(design(**bad))
    with pytest.raises(ValueError):
        apply_buff_wheel.lua_str('a\x01b')


def test_the_tables_keep_english_text():
    """The archive's tables are untouched by Japanese: every course title and text there is the English one, so one
    archive serves every language (the Lua swaps the menu's text in Japanese)."""
    arena = (ROOT / 'data/junon-arena.json').read_text(encoding='utf-8')
    for c in DESIGN['courses']:
        assert json.dumps(c['title']) in arena
        assert json.dumps(apply_course_design.flavor(c, DESIGN)) in arena
        assert json.dumps(c['title_ja'], ensure_ascii=True) not in arena


# -- texts.lua ---------------------------------------------------------------------------------------------------


def test_english_is_exactly_as_before():
    for language in ('en', None):   # an English game, and a game that has not answered yet
        lua = texts_runtime(language)
        assert lua.eval('texts.prompt()') == 'Choose a Mako infusion'
        assert lua.eval('texts.refuse()') == 'Refuse the infusion'
        assert lua.eval("texts.t('menu_title')") == 'JUNON COLOSSEUM'
        assert lua.eval("texts.t('ok')") == 'OK'
        for b in BUFFS['buffs']:
            want = BUFFS['tier_labels'][b['tier']] + apply_buff_wheel.option_label(b)
            got = lua.eval(f'texts.infusion_label(data.buffs[{BUFFS["buffs"].index(b) + 1}])')
            assert got == want
        for c, course in enumerate(DESIGN['courses'], 1):
            assert lua.eval(f'texts.course_title({c})') == course['title']
            assert lua.eval(f'texts.course_text({c})') is None
            assert lua.eval(f'texts.replacement(data.courses[{c}].text)') is None
            assert lua.eval(f'texts.course_by_title({json.dumps(course["title"])})') == c
        # English never fetches a word, only asks the language.
        assert set(lua.eval('asked').values()) <= {PROBE}


def test_the_courses_message_in_english_is_unchanged():
    lua = texts_runtime('en')
    old = "Junon Colosseum's courses are missing from the game's Colosseum table: another mod's archive replaces it and loads after ours."
    fix = 'install its JunonCompat files (SimulatorUpgrade_JunonCompat_9200_P) instead of SimulatorUpgrade_9200_P.'
    assert lua.eval('texts.courses_message(nil)') == old + " Install that mod's Junon Colosseum version if it has one."
    lua.execute(f'conflict = {{mod = "Simulator Upgrade", fix = {json.dumps(fix)}, word = "fix_simulator_upgrade"}}')
    assert lua.eval('texts.courses_message(conflict)') == old + ' For Simulator Upgrade, ' + fix


def test_japanese_window_words_use_the_games_names_and_fit_the_window():
    lua = texts_runtime('ja')
    assert lua.eval('texts.prompt()') == '魔晄注入を選択してください。'
    assert lua.eval('texts.refuse()') == '魔晄注入を受けない'
    assert lua.eval("texts.t('menu_title')") == 'ジュノン・コロッセオ'
    labels = {}
    for i, b in enumerate(BUFFS['buffs'], 1):
        label = lua.eval(f'texts.infusion_label(data.buffs[{i}])')
        assert lua.eval(f'game_lang.width({json.dumps(label, ensure_ascii=False)})') <= 48, label
        assert '{' not in label and not re.search('[A-Za-z]{3}', label.replace('ＡＴＢ', '')), label
        labels[b['id']] = label
    assert labels['Haste'] == 'レア：パーティをヘイスト状態にする'
    assert labels['Regen'] == 'パーティをリジェネ状態にする'
    assert labels['TimeMateria'] == 'レア：じかんを装備（次戦から）'
    assert labels['Gotterdammerung'] == 'エピック：パーティが神々の黄昏を装備'
    assert labels['PrecisionMateria'] == 'レア：ジャストガードきょうかを装備（次戦から）'
    assert labels['StopFoes'] == 'レア：各バトル開始時に敵をストップ状態にする'
    # The names are the game's: asked by key.
    asked = set(lua.eval('asked').values())
    assert '$status_icon_name_011' in asked and '$Item_M_MAG_010' in asked


def test_japanese_uses_the_fallbacks_when_the_game_lacks_a_word():
    lua = texts_runtime('ja', words={PROBE: 'はい'})   # only the language answers
    assert lua.eval('texts.infusion_label(data.buffs[1])') == 'レア：パーティをヘイスト状態にする'
    assert lua.eval('texts.course_title(2)') == '警備兵'


def test_a_name_too_long_for_the_window_is_cut_at_a_whole_character():
    words = game_words()
    words['$Item_E_ACC_0222'] = 'ローチェくんキーホルダー' * 3   # wider than a game word may be: not used
    lua = texts_runtime('ja', words)
    i = [b['id'] for b in BUFFS['buffs']].index('SpeedDemon') + 1
    assert lua.eval(f'texts.infusion_label(data.buffs[{i}])') == 'レア：パーティがローチェくんキーホルダーを装備'
    lua.execute('data.ja.tier_labels.rare = "レア（とても長い名前の階級）："')
    lua.execute('texts.reset(function(key) if key == "$menu_pause_0007_0001" then return "はい" end end)')
    label = lua.eval(f'texts.infusion_label(data.buffs[{i}])')
    assert label.endswith('…') and lua.eval(f'game_lang.width({json.dumps(label, ensure_ascii=False)})') <= 48
    assert lua.eval(f'utf8.len({json.dumps(label, ensure_ascii=False)})') is not None


def test_japanese_course_titles_and_texts():
    lua = texts_runtime('ja')
    titles = [lua.eval(f'texts.course_title({c})') for c in range(1, 15)]
    assert titles[:5] == ['新入り', '警備兵', '鎮圧兵', '擲弾兵', '上級警備兵']
    assert titles[13] == 'なんでも屋さん'
    text = lua.eval('texts.course_text(1)')
    assert text.startswith('神羅が用意した最難関の戦い')
    assert text.endswith('\n２回目以降のクリア報酬：いのり、そせい、リレイズ、ちりょうのいずれか。')
    for c in range(1, 15):
        en = lua.eval(f'data.courses[{c}].text')
        assert lua.eval(f'texts.replacement(data.courses[{c}].text)') == lua.eval(f'texts.course_text({c})')
        assert lua.eval(f'texts.replacement(data.courses[{c}].title)') == titles[c - 1]
        # The menu's title, in either language, names the course.
        assert lua.eval(f'texts.course_by_title(data.courses[{c}].title)') == c
        assert lua.eval(f'texts.course_by_title({json.dumps(titles[c - 1], ensure_ascii=False)})') == c
        # A block showing our text with something after it keeps that part.
        assert lua.eval(f'texts.replacement({json.dumps(en + "<extra>", ensure_ascii=False)})').endswith('<extra>')
    # Text that is not ours, and our Japanese itself, are left alone.
    assert lua.eval("texts.replacement('Corneo Colosseum')") is None
    assert lua.eval("texts.replacement(texts.course_text(3))") is None


def test_the_japanese_courses_message():
    lua = texts_runtime('ja')
    lua.execute('conflict = {mod = "Simulator Upgrade", fix = "english", word = "fix_simulator_upgrade"}')
    text = lua.eval('texts.courses_message(conflict)')
    assert text.startswith('ジュノン・コロッセオのコースが') and 'Simulator Upgradeをお使いの場合は' in text
    assert 'SimulatorUpgrade_JunonCompat_9200_P' in text and 'english' not in text
    assert lua.eval("texts.t('ok')") == 'ＯＫ'


def test_localize_replaces_only_our_text_and_reads_nothing_in_english():
    lua = texts_runtime('ja')
    lua.execute('''
        function block(text)
            local b = {shown = text, sets = 0}
            function b:GetText() local s = self; return {ToString = function() return s.shown end} end
            function b:SetText(t) self.shown = t; self.sets = self.sets + 1 end
            return b
        end
        a, b, c = block('Security Officer'), block('Corneo Colosseum'), block(data.courses[14].text)
        texts.localize(a); texts.localize(b); texts.localize(c); texts.localize(a)
    ''')
    assert lua.eval('a.shown') == '警備兵' and lua.eval('a.sets') == 1
    assert lua.eval('b.shown') == 'Corneo Colosseum' and lua.eval('b.sets') == 0
    assert lua.eval('c.shown').startswith('ソルジャーのさらに上の、ただひとつのランク。')
    lua.globals().use('en')
    lua.execute("d = block('Security Officer'); d.GetText = function() error('read in English') end; ok = texts.localize(d)")
    assert lua.eval('ok') is False


# -- The infusion window and the menu, in the mod --------------------------------------------------------------


def japanese_wheel():
    lua = wheel_runtime()
    lua.execute(f'GAME = {lua_table(game_words())}')
    lua.execute("menu.GetString = function(_, key) return GAME[key] or key end")
    return lua


def test_the_infusion_window_in_japanese_and_the_pick_maps_back():
    lua = japanese_wheel()
    lua.execute('''
        only('Haste for the party', 'Regen for the party', 'Reraise for the party')
        tick(true); spawn('EN1'); tick(true, 3)
        assert(window.text == '魔晄注入を選択してください。', window.text)
        assert(window.options[4] == '魔晄注入を受けない', window.options[4])
        local set = {}
        for _, o in ipairs(window.options) do set[o] = true end
        assert(set['レア：パーティをヘイスト状態にする'] and set['パーティをリジェネ状態にする']
               and set['エピック：パーティをリレイズ状態にする'], table.concat(window.options, ' | '))
        for i, o in ipairs(window.options) do if o == 'エピック：パーティをリレイズ状態にする' then choose(i) end end
        tick(true)
        assert(has('PC0000_Cloud:BSC_Reraise:64') and not has('BSC_Haste') and not has('BSC_Regeneration'))
    ''')


def test_the_japanese_menu_title_names_the_course():
    """The menu shows our Japanese title; the course is still found (it was found by its English title only)."""
    lua = japanese_wheel()
    lua.execute("""
        tick(false)
        menu_title = '警備兵'
        territory = 'terVR_COL30_' .. wheel.draws()[4][1]   -- a stale draw would say course 4
        tick(true); spawn('EN1'); tick(true, 3)
        local got = table.concat(calls, ',')
        assert(not got:find('BSC_Haste', 1, true), got)    -- no Riot rush (course 4)
        assert(got:find('EN1:', 1, true), got)              -- Rivals (course 2) still hardens it
    """)


BRANDING_TEXT = '''
function text_block(name, text)
    local b = {IsValid = function() return true end, IsA = function(_, c) return c.name == '/Script/EndGame.EndTextBlock' end,
               GetFName = function() return {ToString = function() return name end} end, shown = text, sets = 0,
               ColorAndOpacity = {SpecifiedColor = {R = 1, G = 1, B = 1, A = 1}}, SetColorAndOpacity = function() end}
    function b:GetText() local s = self; return {ToString = function() return s.shown end} end
    function b:SetText(t) self.shown = t; self.sets = self.sets + 1 end
    return b
end
'''


def branding_runtime(language):
    lua = test_branding_rows.load()
    lua.execute(f'GAME = {lua_table(game_words())}')
    lua.execute(BRANDING_TEXT)
    lua.execute('''
        data = require('buffwheel_data')
        row = make_row(1)
        row.text = text_block('Txt_Name', 'Security Officer')
        row.WidgetTree.RootWidget = text_block('Txt_Name', 'Security Officer')
        info_title = text_block('Txt_CourseTitle', 'Security Officer')
        info_text = text_block('Txt_Info', data.courses[2].text)
        menu.InfoWindow = {IsValid = function() return true end, Txt_CourseTitle = info_title, Txt_Info = info_text}
    ''')
    language_lookup = ('function(key) if key == "$menu_pause_0007_0001" then return "Yes" end return key end'
                       if language == 'en' else 'function(key) return GAME[key] or key end')
    lua.execute(f"require('texts').reset({language_lookup})")
    return lua


def test_the_menu_rows_and_info_panel_in_japanese():
    lua = branding_runtime('ja')
    lua.execute('setup_item(row, 0); row_change()')
    assert lua.eval('row.WidgetTree.RootWidget.shown') == '警備兵'
    assert lua.eval('info_title.shown') == '警備兵'
    assert lua.eval('info_text.shown').startswith('ランクルール『ライバル』')
    lua.execute('row_change(); row_change()')
    assert lua.eval('info_title.sets') == 1   # replaced once, then left alone


def test_the_menu_in_english_is_untouched():
    lua = branding_runtime('en')
    lua.execute('setup_item(row, 0); row_change()')
    assert lua.eval('row.WidgetTree.RootWidget.shown') == 'Security Officer'
    assert lua.eval('row.WidgetTree.RootWidget.sets') == 0
    assert lua.eval('info_title.sets') == 0 and lua.eval('info_text.sets') == 0
