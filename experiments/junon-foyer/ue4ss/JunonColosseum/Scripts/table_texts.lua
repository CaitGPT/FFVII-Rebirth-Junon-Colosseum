-- Japanese for our data tables' words that the game shows itself, outside the colosseum menu (2026-12-08).
--
-- Our archive's tables hold one language (English), and replacing the game's text tables would break every other
-- mod that touches them. So in Japanese, the game's own widgets showing those words are given the Japanese
-- (texts.TABLE_WORDS) when the game shows them. In English, and in every other language, nothing here reads or sets
-- anything.
--
--   * The guards' wheel (TalkMenu_00_C): "Show Colosseum Invitation". Near the Junon Checkpoint gate, a 100 ms check
--     asks the game whether our guard conversation runs, and gives the showing wheel our words (M.tick, below).
--   * The area map's location label (Map_Btn_00_C, a UEndAreaMapToolTip: the name beside the highlighted location).
--     The area map menu's own list calls hand it over (its TargetButton); a 100 ms check while the map shows keeps our
--     place's name on it.
--   * The item menu (UItem_C, a UEndItemWindow): the Invitation's row as the list sets it up, and its name and
--     description in the menu's EquipInfo panel when the highlight moves (the window's own list calls, after they
--     run).
--   * Message windows (UEndMessageWindow) and the area map's info window, our place's name inside the game's own
--     sentence, from branding.lua's hooks on every End menu's AddToViewportEx and PlayAnimationEx (on_widget).
--
-- Game test, 2026-12-08: the game shows the wheel, the map label and the item menu with no show or animation call a
-- hook sees (on_widget never ran for them), and a first item-menu version hooked UEndMainItemMenu, which the Items
-- menu doesn't use. Hence the list hooks and the two short checks. The leave prompt ("Leave Junon Colosseum") has its
-- Japanese in texts.lua, but nothing in this release opens it.
--
-- Searches: two FindAllOf calls, each bounded (Japanese only, during our conversation or a map opening, until found and
-- then kept, at most one every few seconds). Otherwise only widgets a hook hands over are walked, at most WALK_MAX
-- widgets deep and wide. Classes are checked with IsA before a member is touched (a failed member lookup leaks the Lua
-- C stack in UE4SS 3.0.1).
local texts = require('texts')

local M = {}

local WALK_MAX = 400 -- widgets per walk: a wheel or a message window has well under 100

local classes = nil
local function valid(o)
    if o == nil then return false end
    local ok, alive = pcall(function() return o:IsValid() end)
    return ok and alive == true
end
local function load_classes()
    if classes then return classes end
    classes = {}
    for key, path in pairs({user = '/Script/UMG.UserWidget', panel = '/Script/UMG.PanelWidget',
                            text = '/Script/EndGame.EndTextBlock',
                            wheel = '/Script/EndGame.EndMenuDirectionalSelector',
                            message = '/Script/EndGame.EndMessageWindow',
                            map_info = '/Script/EndGame.EndAreaMapInfoWindow',
                            map_tip = '/Script/EndGame.EndAreaMapToolTip',
                            item_window = '/Script/EndGame.EndItemWindow',
                            area_map = '/Script/EndGame.EndAreaMapMenu'}) do
        local c = StaticFindObject(path)
        if valid(c) then classes[key] = c end
    end
    return classes
end
local function is(w, key)
    local c = load_classes()[key]
    return c ~= nil and w:IsA(c)
end

-- Every text block in w's tree (a UserWidget's WidgetTree, a panel's children), given our Japanese.
-- names: also our names inside the game's own sentences. Returns how many blocks changed.
local function walk(w, names, budget)
    budget = budget or {left = WALK_MAX, changed = 0}
    if budget.left <= 0 or not valid(w) then return budget.changed end
    budget.left = budget.left - 1
    if is(w, 'text') then
        if texts.localize(w, names) then budget.changed = budget.changed + 1 end
        return budget.changed
    end
    if is(w, 'user') then
        local tree = w.WidgetTree
        if valid(tree) then walk(tree.RootWidget, names, budget) end
    end
    if is(w, 'panel') then
        for i = 0, w:GetChildrenCount() - 1 do
            if budget.left <= 0 then break end
            walk(w:GetChildAt(i), names, budget)
        end
    end
    return budget.changed
end
M.walk = walk

-- From branding.lua's hooks on every End menu's AddToViewportEx and PlayAnimationEx (after they run).
function M.on_widget(obj)
    if not texts.known_japanese() or not valid(obj) then return end
    if is(obj, 'wheel') then
        walk(obj, false)
    elseif is(obj, 'message') or is(obj, 'map_info') or is(obj, 'map_tip') then
        walk(obj, true)
    end
end

-- The Items window's own list calls. RegisterHook's second callback runs after the game's code.
M.HOOKS = {
    ['/Script/EndGame.EndItemWindow:OnItemListSetupItem'] = function(self, item)
        if not texts.known_japanese() or not item then return end
        walk(item:get(), false)
    end,
    ['/Script/EndGame.EndItemWindow:OnItemListSelectedIndexChanged'] = function(self)
        if not texts.known_japanese() then return end
        local window = self:get()
        if not valid(window) or not is(window, 'item_window') then return end
        walk(window.EquipInfo, false)
    end,
    -- The area map menu's list calls: its report list's rows as the map opens, its location list as the highlight
    -- moves. The label is the menu's TargetButton (M.map_menu, below).
    ['/Script/EndGame.EndAreaMapMenu:OnReportListSetupItem'] = function(self) M.map_menu(self) end,
    ['/Script/EndGame.EndAreaMapMenu:OnLeftMenuSetupItem'] = function(self) M.map_menu(self) end,
    ['/Script/EndGame.EndAreaMapMenu:OnLeftMenuSelectedIndexChanged'] = function(self) M.map_menu(self) end,
}
function M.register()
    for fn, post in pairs(M.HOOKS) do
        local ok, err = pcall(RegisterHook, fn, function() end, function(...)
            local args = {...}
            pcall(function() post(table.unpack(args)) end)
        end)
        if not ok then print('[JunonColosseum] table_texts: no hook '..fn..': '..tostring(err)..'\n') end
    end
end

-- The area map's location label (Map_Btn_00_C, a UEndAreaMapToolTip: the name beside the highlighted location). The
-- game sets its Txt_Title from its own code as the highlight moves, with no call a hook sees. The label lives as long
-- as the game (EndGameInstance...Map_Btn_00_C_<n>): the area map menu's list calls hand it over the first time (its
-- TargetButton), and it is kept. While the map shows, a check every MAP_POLL_MS gives it our place's name.
M.MAP_POLL_MS = 100
M.MAP_SEARCH_GAP_S = 5
local map_tip, area_menu, map_polling, last_search = nil, nil, false, nil
local last_note = nil
local function note(s) -- logged once per change: what was found
    if s ~= last_note then last_note = s; print('[JunonColosseum] table_texts: '..s..'\n') end
end

-- A fallback if the menu's TargetButton is not the label.
-- whole-game-search ok: only in Japanese, only from the area map menu's calls, only until the label is found (then kept),
-- and at most one per MAP_SEARCH_GAP_S.
local function search_map_tip()
    if valid(map_tip) then return map_tip end
    map_tip = nil
    local now = os.time()
    if last_search and now - last_search < M.MAP_SEARCH_GAP_S then return nil end
    last_search = now
    for _, o in ipairs(FindAllOf('Map_Btn_00_C') or {}) do
        if valid(o) and not o:GetFullName():find('Default__', 1, true) then
            map_tip = o
            break
        end
    end
    note(map_tip and ('map label '..map_tip:GetFullName()) or 'map label not found')
    return map_tip
end

local function shows(w)
    if not valid(w) then return false end
    local ok, shown = pcall(function() return w:IsVisible() end)
    return ok and shown == true
end

-- On the game thread: true while the label or the area map menu shows (after giving the label our name if it shows
-- ours). The label hides for a moment as the highlight moves; the menu stays.
function M.tend_map_tip()
    local tip = map_tip
    if not valid(tip) then return false end
    if not shows(tip) then return shows(area_menu) end
    local title = tip.Txt_Title
    if valid(title) then texts.localize(title, true) end
    return true
end

local function start_map_poll()
    if map_polling or not M.tend_map_tip() then return end
    map_polling = true
    local waiting = false
    LoopAsync(M.MAP_POLL_MS, function()
        if not map_polling then return true end
        if waiting then return false end
        waiting = true
        ExecuteInGameThread(function()
            waiting = false
            local ok, shown = pcall(M.tend_map_tip)
            if not (ok and shown) then map_polling = false end
        end)
        return false
    end)
end

-- From the area map menu's list calls (M.HOOKS, after the game's code), in Japanese: the label is found the first time
-- (the menu's TargetButton) and kept, and the check starts.
function M.map_menu(self)
    if not texts.known_japanese() or not self then return end
    local menu = self:get()
    if not valid(menu) or not is(menu, 'area_map') then return end
    area_menu = menu
    if not valid(map_tip) then
        local button = menu.TargetButton
        if valid(button) and is(button, 'map_tip') then
            map_tip = button
            note('map label '..button:GetFullName())
        else
            note('map TargetButton: '..(valid(button) and button:GetFullName() or 'none'))
            search_map_tip()
        end
    end
    if valid(map_tip) then start_map_poll() end
end

-- The guards' wheel (TalkMenu_00_C): "Show Colosseum Invitation". The game shows it with no call a hook sees (the
-- show and animation hooks above never fired for it, 2026-12-08 game test). So in Japanese, while the player is
-- near the Junon Checkpoint gate, a check every MAP_POLL_MS asks the game whether our guard conversation runs (one
-- call), and while it does, gives the wheel our words. The wheel is found once by its class, during that
-- conversation, and kept.
M.GUARD_GATE = {x = -63550, y = 97098, r = 2500} -- the checkpoint gate (cm); both guards are within 10 m of it
M.GUARD_EVENTS = {'PV_Mod_JunonColosseum_Guard', 'PV_Mod_JunonColosseum_Guard_0010'}
M.WHEEL_SEARCH_GAP_S = 2
local wheel, player, guard_watch, last_wheel_search = nil, nil, false, nil

local function near_gate(pawn)
    if not valid(pawn) then return false end
    local ok, at = pcall(function() return pawn:K2_GetActorLocation() end)
    if not (ok and at) then return false end
    local dx, dy = at.X - M.GUARD_GATE.x, at.Y - M.GUARD_GATE.y
    return dx * dx + dy * dy <= M.GUARD_GATE.r * M.GUARD_GATE.r
end

local function guard_talk_running()
    local api = StaticFindObject('/Script/EndGame.Default__EndTalkAPI')
    if not valid(api) then return false end
    for _, id in ipairs(M.GUARD_EVENTS) do
        local ok, running = pcall(function() return api:IsPlannerEventRunning(FName(id)) end)
        if ok and running == true then return true end
    end
    return false
end

-- whole-game-search ok: only in Japanese, only while our guard conversation runs, only until a showing wheel is
-- found (then kept), and at most one per WHEEL_SEARCH_GAP_S.
local function find_wheel()
    if valid(wheel) and shows(wheel) then return wheel end
    local now = os.time()
    if last_wheel_search and now - last_wheel_search < M.WHEEL_SEARCH_GAP_S then return nil end
    last_wheel_search = now
    for _, o in ipairs(FindAllOf('TalkMenu_00_C') or {}) do
        if valid(o) and not o:GetFullName():find('Default__', 1, true) and shows(o) then
            wheel = o
            note('wheel '..o:GetFullName())
            return wheel
        end
    end
    return nil
end

-- On the game thread: true while the watch should go on (the player still near the gate).
function M.tend_guard_wheel()
    if not near_gate(player) then return false end
    if guard_talk_running() then
        local w = find_wheel()
        if w then walk(w, false) end
    end
    return true
end

local function start_guard_watch()
    if guard_watch then return end
    guard_watch = true
    local waiting = false
    LoopAsync(M.MAP_POLL_MS, function()
        if not guard_watch then return true end
        if waiting then return false end
        waiting = true
        ExecuteInGameThread(function()
            waiting = false
            local ok, go_on = pcall(M.tend_guard_wheel)
            if not (ok and go_on) then guard_watch = false end
        end)
        return false
    end)
end

-- From main.lua's 1 s tick, on the game thread (pawn: the player's). In Japanese: the map label kept from a map
-- opening, shown again; the guards' wheel watch near the checkpoint gate.
function M.tick(pawn)
    if not texts.known_japanese() then return end
    if not map_polling and valid(map_tip) then start_map_poll() end
    if not guard_watch and near_gate(pawn) then
        player = pawn
        start_guard_watch()
    end
end

return M
