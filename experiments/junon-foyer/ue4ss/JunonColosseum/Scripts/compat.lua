-- Compatibility with our other mods.
-- Training Dummy adds three Combat Simulator courses to the same Colosseum
-- tables our archive replaces, and our archive loads over Training Dummy's
-- (its _999_P name mounts later). So our archive carries those three courses
-- too, shown only through FLAG: this sets it when Training Dummy is installed
-- and enabled and the Grasslands simulator is open (the course's own
-- condition). Without Training Dummy they stay hidden. Biome Randomizer and
-- Battle Meters ship no table changes and need nothing here.
local paths = require('paths')
local M = {}
local FLAG = 'stfMod_JunonColosseum_TrainingDummyShown'
local VR_OPEN = 'stf1210_CHOFA_VROpen_Gras'

local function read(path)
    local f = io.open(path, 'rb')
    if not f then return nil end
    local text = f:read('a') or ''
    f:close()
    return text
end

-- UE4SS starts a mod when mods.txt lists it with 1 or its folder has enabled.txt.
function M.mod_enabled(name)
    local mods = paths.mod..'../'
    if not read(mods..name..'/Scripts/main.lua') then return false end
    if read(mods..name..'/enabled.txt') then return true end
    for line in (read(mods..'mods.txt') or ''):gmatch('[^\r\n]+') do
        local key, value = line:match('^%s*([%w_%-]+)%s*:%s*(%d+)')
        if key == name then return value == '1' end
    end
    return false
end

-- mods.txt and the folders are read once: UE4SS reads them only at start-up.
M.training_dummy = M.mod_enabled('TrainingDummy')

function M.tick(db)
    local want = M.training_dummy and db:IsStoryFlag(FName(VR_OPEN)) == true
    if db:IsStoryFlag(FName(FLAG)) ~= want then db:SetStoryFlagBP(FName(FLAG), want) end
end

-- Are our courses in the Colosseum table the game loaded? Another mod's archive
-- that replaces that table, built without our rows and loading after ours,
-- hides all 14 (live 2026-11-28 and 29, Simulator Upgrade's standard archive
-- installed beside ours: a press on the board went straight to a black
-- "Get Ready", then the game stopped, out of memory or on a bad read). The
-- native helper finds each course's round list in the loaded table and appends
-- "applied ok=.. bad=.. lists=N .." to junon-rounds.ack for every draw; lists=0
-- means not one course is there. 'unknown' until the helper has answered this
-- session (or for good, if its version check switched it off).
local ACK = paths.mod..'junon-rounds.ack'
local function size(path)
    local f = io.open(path, 'rb')
    if not f then return 0 end
    local n = f:seek('end') or 0
    f:close()
    return n
end
local ack_from = size(ACK) -- earlier sessions' lines
M.courses = 'unknown'
function M.read_courses()
    if M.courses ~= 'unknown' then return M.courses end -- the tables don't change in a session
    local f = io.open(ACK, 'rb')
    if not f then return M.courses end
    local n = f:seek('end') or 0
    if n < ack_from then ack_from = 0 end -- the file was emptied since
    f:seek('set', ack_from)
    local text = f:read('a') or ''
    f:close()
    for lists in text:gmatch('applied ok=%d+ bad=%d+ lists=(%d+)') do
        M.courses = tonumber(lists) > 0 and 'present' or 'missing'
    end
    return M.courses
end

-- Archives known to replace the Colosseum tables without our rows, and what to
-- install instead. UE4SS's Mods folder is End/Binaries/Win64/ue4ss/Mods or, in
-- the other UE4SS build, End/Binaries/Win64/Mods.
M.CONFLICTS = {
    {file = 'SimulatorUpgrade_9200_P.utoc', mod = 'Simulator Upgrade',
     fix = 'install its JunonCompat files (SimulatorUpgrade_JunonCompat_9200_P) instead of SimulatorUpgrade_9200_P.',
     -- the fix in the player's language: texts.lua's word
     word = 'fix_simulator_upgrade'},
}
function M.conflict()
    for _, up in ipairs({'../../../../../Content/Paks/~mods/', '../../../../Content/Paks/~mods/'}) do
        for _, c in ipairs(M.CONFLICTS) do
            local f = io.open(paths.mod..up..c.file, 'rb')
            if f then f:close(); return c end
        end
    end
    return nil
end
-- In the game's text language (texts.lua; English exactly as below). Called on the game thread (foyer.lua's tick).
function M.courses_message()
    local c = M.conflict()
    local ok, texts = pcall(require, 'texts')
    if ok and texts then
        local ok2, text = pcall(texts.courses_message, c)
        if ok2 and type(text) == 'string' then return text end
    end
    local text = "Junon Colosseum's courses are missing from the game's Colosseum table: another mod's archive replaces it and loads after ours."
    if c then return text..' For '..c.mod..', '..c.fix end
    return text..' Install that mod\'s Junon Colosseum version if it has one.'
end

return M
