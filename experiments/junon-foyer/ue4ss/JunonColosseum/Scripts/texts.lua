-- The mod's words in the game's text language (2026-12-08, after a Japanese player asked).
--
-- Japanese players see our text in Japanese; every other language keeps the English, exactly as before (game_lang
-- never fetches English). The language is the one set in the game's Options (Language Text & Audio > Text &
-- Subtitles), asked of the game once (game_lang.lua).
--
-- Where the words come from:
--   * The colosseum menu's course titles and texts are in our archive's tables as English text, and a table holds one
--     language. They stay English there; in Japanese, branding.lua replaces them on the menu's own text blocks as the
--     game fills them (M.localize), with the Japanese from buffwheel_data.lua (course-design.json title_ja, flavor_ja).
--     Five course titles are the game's own enemy names (title_key), fetched in the player's language.
--   * The Mako infusion window, the menu title and the "courses missing" window are ours, written from Lua: their
--     Japanese is here and in buffwheel_data.lua (buffs.json ja). Status, accessory and materia names are the game's
--     own words (name_key, $Item_<materia>), with the game's Japanese (name_ja) as the fallback.
--   * Our tables' words that the game shows outside the menu (TABLE_WORDS below): the guards' "Show Colosseum
--     Invitation", the leave prompt, the Invitation's name and description, the map name. The guards' question and
--     their "No." are the game's own keys in the table itself, so every language has them. The rest stay English in
--     the tables; in Japanese, table_texts.lua replaces them on the game's own widgets (the dialogue wheel, message
--     windows, the map's info window, the item menu) as they are shown.
--   * Not translated: the native helper's Windows error dialog. See CHANGELOG 1.2.6.
--
-- Our own Japanese is marked "ours" (here and in the data files) for a native speaker to check.
-- GetString runs on the game thread: everything here is called from game-thread code (the 1 s tick, the menu hooks).
local game_lang = require('game_lang')
local data = require('buffwheel_data')

local M = {}

M.LABEL_MAX = 48 -- the infusion window's options, in columns (apply_buff_wheel.LABEL_MAX)
M.NAME_MAX = 30  -- a game word longer than this (in columns) is not used as a name

local WORDS = {
    menu_title = {en = 'JUNON COLOSSEUM', ja = 'ジュノン・コロッセオ'}, -- ours (as コルネオ・コロッセオ)
    -- The game's OK (a Resident key; its English is OK too).
    ok = {en = 'OK', key = '$minigame_cardgame_cardbout_cannot_start_yes', ja = 'ＯＫ'},
    -- ours: compat.lua's window when another mod's archive hides our courses.
    courses_missing = {en = "Junon Colosseum's courses are missing from the game's Colosseum table: another mod's archive replaces it and loads after ours.",
                       ja = 'ジュノン・コロッセオのコースが、ゲームのコロシアムのデータにありません。別のMODのアーカイブがこのデータを置き換え、こちらより後に読み込まれています。'},
    courses_fix = {en = ' For {mod}, {fix}',
                   ja = '{mod}をお使いの場合は、{fix}'},
    fix_simulator_upgrade = {
        en = 'install its JunonCompat files (SimulatorUpgrade_JunonCompat_9200_P) instead of SimulatorUpgrade_9200_P.',
        ja = 'SimulatorUpgrade_9200_Pの代わりに、JunonCompatファイル（SimulatorUpgrade_JunonCompat_9200_P）を導入してください。'},
    courses_other = {en = " Install that mod's Junon Colosseum version if it has one.",
                     ja = 'そのMODにジュノン・コロッセオ対応版があれば、そちらを導入してください。'},
}

-- Our tables' own text (data/junon-arena.json; tests/test_japanese.py keeps `en` equal to the tables), shown by the
-- game itself outside our menu. All ours.
local TABLE_WORDS = {
    -- Item key_Mod_JunonColosseumInvitation: ItemNameLabel, ItemDetailLabel (as the game's key items: 〜です。).
    invitation_name = {en = 'Junon Colosseum Invitation', ja = 'ジュノン・コロッセオ招待状'},
    invitation_detail = {en = 'An invitation earned by defeating Roche in Nibel. Grants access to the Junon Colosseum.',
                         ja = 'ニブルエリアでローチェを倒して手に入れた招待状です。ジュノン・コロッセオに入場できます。'},
    -- PlannerEvent PV_Mod_JunonColosseum_Guard_0010: the guards' wheel answer (the game's choices: 〜を渡す).
    show_invitation = {en = 'Show Colosseum Invitation', ja = '招待状を見せる'},
    -- PlannerEvent PV_Mod_JunonColosseum_Exit_0010: the leave wheel's question, answered Yes/No (〜に移動しますか？).
    leave_prompt = {en = 'Leave Junon Colosseum', ja = 'ジュノン・コロッセオを出ますか？'},
    -- Hub HubNameText, MapIconInfo InText: the map and fast-travel name (also inside the game's own sentences).
    place_name = {en = 'Junon Colosseum', ja = 'ジュノン・コロッセオ'},
}
M.TABLE_WORDS = TABLE_WORDS
for name, word in pairs(TABLE_WORDS) do WORDS[name] = word end

M.L = game_lang.new({
    words = WORDS,
    log = function(line) print('[JunonColosseum] '..line..'\n') end,
})

function M.japanese() return M.L:language() == 'ja' end

-- Japanese, as already answered by the game: asks nothing. For hooks that fire from the title screen on (every
-- menu's show and animation calls), where asking would call the game before the mod's first game-thread call; the
-- once-a-second tick asks (main.lua).
function M.known_japanese() return M.L.lang == 'ja' end

function M.t(name, values) return M.L:t(name, values) end

-- The game's word for a key in the player's language (one line, no markup), else the fallback.
local function game_word(key, fallback)
    return (key and M.L:game(key, M.NAME_MAX)) or fallback
end

-- The infusion window ---------------------------------------------------------------------------------------------

function M.prompt()
    if M.japanese() and data.ja then return data.ja.prompt end
    return data.prompt
end

function M.refuse()
    if M.japanese() and data.ja then return data.ja.refuse end
    return data.refuse or 'Refuse the infusion'
end

-- An infusion's option: its tier label ("Rare: ", "Epic: ") and its own. In Japanese the name in it is the game's own
-- word, and the whole option is cut to the window's width at a whole character.
function M.infusion_label(b)
    if not (M.japanese() and b.ja and data.ja) then
        return ((data.tier_labels or {})[b.tier] or '')..b.label
    end
    local body = game_lang.fill(b.ja, {name = game_word(b.name_key, b.name_ja)})
    return game_lang.cut(((data.ja.tier_labels or {})[b.tier] or '')..body, M.LABEL_MAX)
end

-- Course titles and texts -------------------------------------------------------------------------------------------

local course_titles, course_texts, swaps = {}, {}, nil

-- Course c's title in the player's language (English: as the table ships it).
function M.course_title(c)
    local course = data.courses[c]
    if not course then return nil end
    if not (M.japanese() and course.title_ja) then return course.title end
    if not course_titles[c] then course_titles[c] = game_word(course.title_key, course.title_ja) end
    return course_titles[c]
end

-- Course c's text in Japanese, with its repeat-clear list of the game's own materia names; nil in English.
function M.course_text(c)
    local course = data.courses[c]
    if not (course and course.flavor_ja and data.repeat_clears_ja and M.japanese()) then return nil end
    if not course_texts[c] then
        local names = {}
        for i, m in ipairs(course.repeat_clears or {}) do
            names[i] = game_word('$Item_'..m, (data.materia_ja or {})[m] or m)
        end
        course_texts[c] = game_lang.fill(data.repeat_clears_ja, {flavor = course.flavor_ja, list = M.L:list(names)})
    end
    return course_texts[c]
end

-- Which course a title names, in English (as the table ships it) or as shown in the player's language.
function M.course_by_title(text)
    if type(text) ~= 'string' or text == '' then return nil end
    for c, course in ipairs(data.courses) do
        if course.title == text then return c end
    end
    if not M.japanese() then return nil end
    for c in ipairs(data.courses) do
        if M.course_title(c) == text then return c end
    end
    return nil
end

-- English text as our tables ship it -> the text to show in the player's language. Japanese only; nil otherwise.
local function build_swaps()
    swaps = {exact = {}, prefix = {}}
    for c, course in ipairs(data.courses) do
        local title, text = M.course_title(c), M.course_text(c)
        if title and title ~= course.title then swaps.exact[course.title] = title end
        if text and course.text then
            swaps.exact[course.text] = text
            swaps.prefix[#swaps.prefix+1] = {en = course.text, ja = text}
        end
    end
    for _, word in pairs(TABLE_WORDS) do swaps.exact[word.en] = word.ja end
    return swaps
end

-- The text to show instead of `text`, or nil when it is not one of ours (or the player's language is not Japanese).
-- A block that shows one of our course texts with something after it keeps that part.
function M.replacement(text)
    if type(text) ~= 'string' or text == '' or not M.japanese() then return nil end
    local s = swaps or build_swaps()
    local exact = s.exact[text]
    if exact then return exact end
    for _, p in ipairs(s.prefix) do
        if #text > #p.en and text:sub(1, #p.en) == p.en then return p.ja..text:sub(#p.en + 1) end
    end
    return nil
end

local function replace_plain(text, en, ja)
    local out, from = {}, 1
    while true do
        local i, j = text:find(en, from, true)
        if not i then break end
        out[#out+1] = text:sub(from, i - 1)..ja
        from = j + 1
    end
    if from == 1 then return text end
    out[#out+1] = text:sub(from)
    return table.concat(out)
end

-- The game's own sentence with our Invitation's or place's English name in it (the fast-travel question:
-- 『Junon Colosseum』に移動しますか？), with the Japanese name instead; nil when neither is in it. Japanese only: no
-- Japanese text has these English words of its own.
function M.replace_names(text)
    if type(text) ~= 'string' or text == '' or not M.japanese() then return nil end
    local new = replace_plain(text, TABLE_WORDS.invitation_name.en, TABLE_WORDS.invitation_name.ja)
    new = replace_plain(new, TABLE_WORDS.place_name.en, TABLE_WORDS.place_name.ja)
    if new == text then return nil end
    return new
end

-- Replace one text block's text if it shows ours. Returns true when it changed. In English nothing is read.
-- names: also our names inside the game's own sentences (M.replace_names).
function M.localize(block, names)
    if block == nil or not M.japanese() then return false end
    local ok, text = pcall(function() return block:GetText():ToString() end)
    if not ok then return false end
    local new = M.replacement(text) or (names and M.replace_names(text)) or nil
    if not new then return false end
    -- EndTextBlock:SetText takes a string; a plain TextBlock takes FText.
    if pcall(function() block:SetText(new) end) then return true end
    return pcall(function() block:SetText(FText(new)) end)
end

-- The "courses missing" window (compat.lua): English exactly as before, Japanese with the fix's own words.
function M.courses_message(conflict)
    if not M.japanese() then
        local text = WORDS.courses_missing.en
        if conflict then return text..' For '..conflict.mod..', '..conflict.fix end
        return text..WORDS.courses_other.en
    end
    local text = M.t('courses_missing')
    if conflict then
        local fix = conflict.word and WORDS[conflict.word] and M.t(conflict.word) or conflict.fix
        return text..M.t('courses_fix', {mod = conflict.mod, fix = fix})
    end
    return text..M.t('courses_other')
end

-- Tests: forget what was worked out (the language and the words).
function M.reset(lookup)
    M.L = game_lang.new({words = WORDS, lookup = lookup, log = function() end})
    course_titles, course_texts, swaps = {}, {}, nil
end

return M
