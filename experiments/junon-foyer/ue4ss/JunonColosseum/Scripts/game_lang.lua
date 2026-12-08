-- Copied unchanged from CaitGPT/FFVII-Modding skills/create-rebirth-mod/scripts/lua/game_lang.lua at d9919526.
-- game_lang: a mod's words in the game's text language, with English as the fallback, and Japanese-safe text tools.
--
--   local game_lang = require("game_lang")
--   local L = game_lang.new({
--       force = config.language,            -- optional: "auto" (default), "en", "ja", ...
--       log = function(line) print("[MyMod] " .. line .. "\n") end,
--       words = {
--           title = { en = "Custom Training", ja = "カスタムトレーニング" },
--           -- A word the game has: its key, fetched in the player's language; `ja` is only the fallback.
--           retry = { en = "Retry", key = "$menu_field_worldreport_button_retry", ja = "リトライ" },
--           -- Values by name, so each language keeps its own word order.
--           at_most = { en = "At most {n} {name}", ja = "{name}は同時に{n}体まで" },
--       },
--   })
--   L:t("title")                       --> "カスタムトレーニング" in Japanese, "Custom Training" otherwise
--   L:t("at_most", { n = 2, name = L:game("$en_Zuu_StandardEnd2") or "Zu" })
--   L:game("$Item_<row>")              --> the game's own text for a key in the player's language, or nil
--   game_lang.cut("ヴィンセント・ヴァレンタイン", 12) --> "ヴィンセン…": whole characters, full width counts 2
--
-- Which language: the game is asked. UEndMenuAPI:GetString answers in the language chosen in the game's Options
-- (Language Text & Audio > Text & Subtitles), so the text of a fixed key tells it: PROBE is the fight Pause menu's
-- "Yes", in the resident text table, which is always loaded. Kana means Japanese, hangul Korean, ideographs alone
-- Chinese; the European languages are told by their word for Yes. The engine's culture (Kismet GetCurrentLanguage) is
-- not used: it follows Windows or the launcher, not the game's option. The answer is kept: the option takes effect only
-- after a restart. Until the game answers (very early start-up), words are English and the question is asked again.
--
-- English is never fetched: `en` is shown as written, so a mod in English looks exactly as before. Other languages get
-- the game's text for `key`, else their own entry (`ja`, `fr`, ...), else English. GetString runs on the game thread:
-- call L:t, L:game and L:language from game-thread code (hooks, ExecuteInGameThread), never from a bare LoopAsync.
-- Simulator Upgrade 1.0.4 (ui_text.lua) is where this was worked out.
local M = {}
M.__index = M

M.PROBE = "$menu_pause_0007_0001" -- "Yes" (End the battle and return to the selection screen? Yes / No)
M.YES = { Yes = "en", Oui = "fr", Ja = "de", ["S\195\172"] = "it", ["S\195\173"] = "es", ["S\195\173."] = "es",
          Sim = "pt" }
M.MENU_API = "/Script/EndGame.Default__EndMenuAPI"

-- Text --------------------------------------------------------------------------------------------------------------

-- Full width (two columns, as the game's fonts draw them): CJK, kana, hangul, full-width forms.
local function wide(cp)
    return cp >= 0x1100 and (cp <= 0x115F or (cp >= 0x2E80 and cp <= 0xA4CF) or (cp >= 0xAC00 and cp <= 0xD7A3)
        or (cp >= 0xF900 and cp <= 0xFAFF) or (cp >= 0xFE30 and cp <= 0xFE4F) or (cp >= 0xFF00 and cp <= 0xFF60)
        or (cp >= 0xFFE0 and cp <= 0xFFE6))
end
M.wide = wide

-- Width in Latin columns: a full-width character counts 2. Text that isn't valid UTF-8 counts its bytes.
function M.width(text)
    text = tostring(text or "")
    if not utf8.len(text) then return #text end
    local w = 0
    for _, cp in utf8.codes(text) do w = w + (wide(cp) and 2 or 1) end
    return w
end

-- Characters, not bytes. string.len and string.sub count bytes: a Japanese character is 3, so a byte cut splits it
-- and the game shows a broken glyph or drops the whole text.
function M.len(text)
    text = tostring(text or "")
    return utf8.len(text) or #text
end

-- Characters i..j (1-based, negatives from the end, as string.sub), never part of one.
function M.sub(text, i, j)
    text = tostring(text or "")
    local n = utf8.len(text)
    if not n then return text:sub(i, j) end
    j = j or -1
    if i < 0 then i = math.max(n + i + 1, 1) elseif i == 0 then i = 1 end
    if j < 0 then j = n + j + 1 elseif j > n then j = n end
    if i > j then return "" end
    local from = utf8.offset(text, i)
    local to = utf8.offset(text, j + 1)
    return text:sub(from, (to or #text + 1) - 1)
end

-- Text no wider than `columns`, cut at a whole character. When cut, `mark` (default "…") ends it, inside the width.
function M.cut(text, columns, mark)
    text = tostring(text or "")
    if M.width(text) <= columns then return text end
    if not utf8.len(text) then return text:sub(1, columns) end
    mark = mark == nil and "…" or mark
    local room, out, w = columns - M.width(mark), {}, 0
    for _, cp in utf8.codes(text) do
        local cw = wide(cp) and 2 or 1
        if w + cw > room then break end
        out[#out + 1] = utf8.char(cp)
        w = w + cw
    end
    return table.concat(out) .. mark
end

-- At most `bytes` bytes, cut at a whole character: for a fixed byte buffer (a native field, a save string).
function M.cut_bytes(text, bytes)
    text = tostring(text or "")
    if #text <= bytes then return text end
    if not utf8.len(text) then return text:sub(1, bytes) end
    local last = 0
    for p, cp in utf8.codes(text) do
        local stop = p - 1 + #utf8.char(cp)
        if stop > bytes then break end
        last = stop
    end
    return text:sub(1, last)
end

-- Lines no wider than `columns`: breaks at spaces in Latin text and between any two characters in Japanese (no line
-- starts with 、。」）・ー or other closing marks). Words wider than a line are cut by M.cut.
local NO_START = {}
for _, c in ipairs({ "、", "。", "，", "．", "」", "』", "）", "】", "〕", "・", "ー", "！", "？", "…", "ぁ", "ぃ", "ぅ",
                     "ぇ", "ぉ", "っ", "ゃ", "ゅ", "ょ", "ァ", "ィ", "ゥ", "ェ", "ォ", "ッ", "ャ", "ュ", "ョ", "%", ")", ",",
                     ".", "!", "?", ":" }) do NO_START[c] = true end
function M.wrap(text, columns)
    local lines = {}
    for para in (tostring(text or "") .. "\n"):gmatch("(.-)\n") do
        if not utf8.len(para) then
            lines[#lines + 1] = para
        else
            -- Units: a Latin word, or one full-width character; sp = a space before it.
            local units, word, space = {}, nil, false
            for _, cp in utf8.codes(para) do
                local c = utf8.char(cp)
                if c == " " then
                    if word then units[#units + 1] = word; word = nil end
                    space = true
                elseif wide(cp) then
                    if word then units[#units + 1] = word; word = nil end
                    units[#units + 1] = { t = c, w = 2, sp = space }
                    space = false
                elseif word then
                    word.t, word.w = word.t .. c, word.w + 1
                else
                    word, space = { t = c, w = 1, sp = space }, false
                end
            end
            if word then units[#units + 1] = word end
            local line, w = {}, 0
            local function measure()
                w = 0
                for k, u in ipairs(line) do w = w + u.w + ((k > 1 and u.sp) and 1 or 0) end
            end
            local function emit()
                local out = {}
                for k, u in ipairs(line) do out[#out + 1] = ((k > 1 and u.sp) and " " or "") .. u.t end
                lines[#lines + 1] = table.concat(out)
            end
            for _, u in ipairs(units) do
                if #line > 0 and w + u.w + (u.sp and 1 or 0) > columns then
                    local carry = {}
                    if NO_START[M.sub(u.t, 1, 1)] and #line > 1 then carry = { table.remove(line) } end
                    emit()
                    line = carry
                    measure()
                end
                if #line == 0 and u.w > columns then u = { t = M.cut(u.t, columns), w = columns } end
                line[#line + 1] = u
                measure()
            end
            emit()
        end
    end
    return lines
end

-- Values into a template: "{name}" takes values.name. A missing value leaves the braces, so a mistake shows.
function M.fill(template, values)
    if not values then return template end
    return (template:gsub("{([%w_]+)}", function(name)
        local v = values[name]
        if v == nil then return nil end
        return tostring(v)
    end))
end

-- The language --------------------------------------------------------------------------------------------------------

-- The language a "Yes" is in: "ja", "ko", "zh", "en", "fr", "de", "it", "es", "pt", "other", or nil for no answer.
function M.classify(yes)
    if type(yes) ~= "string" or yes == "" or yes == M.PROBE or not utf8.len(yes) then return nil end
    local han = false
    for _, cp in utf8.codes(yes) do
        if (cp >= 0x3040 and cp <= 0x30FF) or (cp >= 0x31F0 and cp <= 0x31FF) or (cp >= 0xFF66 and cp <= 0xFF9F) then
            return "ja"
        end
        if (cp >= 0xAC00 and cp <= 0xD7A3) or (cp >= 0x1100 and cp <= 0x11FF) or (cp >= 0x3130 and cp <= 0x318F) then
            return "ko"
        end
        if cp >= 0x4E00 and cp <= 0x9FFF then han = true end
    end
    if han then return "zh" end
    return M.YES[(yes:gsub("^[ \t]+", ""):gsub("[ \t]+$", ""))] or "other"
end

-- The game's text for a key through UEndMenuAPI's default object (kept; a default object is never freed), or nil.
-- GetString echoes a key it doesn't know (and a key without its "$"), so an echo is nil.
local menu_api
local function to_text(v)
    if type(v) == "string" then return v end
    if v == nil then return nil end
    local ok, s = pcall(function() return v:ToString() end)
    return ok and s or nil
end
function M.game_lookup(key)
    if type(key) ~= "string" or key == "" then return nil end
    if not menu_api then
        local ok, o = pcall(StaticFindObject, M.MENU_API)
        local valid = ok and o and pcall(function() return o:IsValid() end) and o:IsValid()
        if not valid then return nil end
        menu_api = o
    end
    local ok, v = pcall(function() return menu_api:GetString(key) end)
    local text = ok and to_text(v) or nil
    if type(text) ~= "string" or text == "" or text == key or text == key:gsub("^%$", "") then return nil end
    return text
end

-- A game text usable as a word: one line, no markup. A leading button tag ("<button=cancel> Back") and the spaces
-- around it go (ASCII, no-break, ideographic). Too wide (columns, default 40) or holding markup: nil.
local function trim(s)
    local prev
    repeat
        prev = s
        for _, sp in ipairs({ "\227\128\128", "\194\160", " ", "\t" }) do
            if s:sub(1, #sp) == sp then s = s:sub(#sp + 1) end
            if #s >= #sp and s:sub(-#sp) == sp then s = s:sub(1, -#sp - 1) end
        end
    until s == prev
    return s
end
function M.clean(text, columns)
    if type(text) ~= "string" or text == "" or not utf8.len(text) then return nil end
    text = trim((text:gsub("^<button=[^>]*>", ""):gsub("<nbsp>", " ")))
    if text == "" or text:find("[<>$\r\n%z]") or M.width(text) > (columns or 40) then return nil end
    return text
end

-- Words -------------------------------------------------------------------------------------------------------------

-- options: words (name -> { en, key?, ja?, ... }), force ("auto", "en", "ja", ...), lookup(key) -> text (default
-- M.game_lookup), log(line).
function M.new(options)
    options = options or {}
    local self = setmetatable({ words = options.words or {}, lookup = options.lookup or M.game_lookup,
                                log = options.log or function() end, cache = {} }, M)
    local force = options.force
    if force and force ~= "" and force ~= "auto" then
        self.lang = force
        self.log("language\t" .. force .. " (set in the mod's settings)")
    end
    return self
end

-- The language ("en", "ja", ...), asked of the game once it answers; "en" until then.
function M:language()
    if self.lang then return self.lang end
    local ok, yes = pcall(self.lookup, M.PROBE)
    local lang = ok and M.classify(yes) or nil
    if not lang then
        if not self.no_answer_logged then
            self.no_answer_logged = true
            self.log("language\tno answer from the game yet: English for now")
        end
        return "en"
    end
    self.lang = lang
    self.log("language\t" .. lang .. "\tthe game's Yes reads " .. tostring(yes))
    return lang
end

function M:english() return self:language() == "en" end
function M:japanese() return self:language() == "ja" end

-- The game's own text for a key in the player's language (cleaned when `columns` is given), or nil. Never in English
-- unless `even_english`: an English mod keeps its own words byte for byte.
function M:game(key, columns, even_english)
    if not key or (self:english() and not even_english) then return nil end
    local c = self.cache[key]
    if c == nil then
        local ok, t = pcall(self.lookup, key)
        t = ok and t or nil
        if columns then t = M.clean(t, columns) end
        c = t or false
        self.cache[key] = c
    end
    return c or nil
end

-- A word by name, values filled in. Unknown names come back as they are, so a missing word shows.
function M:t(name, values)
    local w = self.words[name]
    if not w then return name end
    local lang = self:language()
    local text
    if lang == "en" then
        text = w.en
    else
        if w.key and not (w.skip and w.skip[lang]) then text = self:game(w.key, w.columns or 40) end
        text = text or w[lang] or w.en
    end
    if type(text) == "function" then return text(values or {}, self) end
    return M.fill(text or name, values)
end

-- A list in the language: "A, B and C" / "A、B、C".
function M:list(items)
    local n = #items
    if n == 0 then return "" end
    if self:language() == "ja" then return table.concat(items, "、") end
    if n == 1 then return tostring(items[1]) end
    return table.concat(items, ", ", 1, n - 1) .. " and " .. tostring(items[n])
end

return M
