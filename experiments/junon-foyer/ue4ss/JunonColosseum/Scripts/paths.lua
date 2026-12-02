-- Where this mod keeps its files, on any machine.
-- M.mod: the mod's own folder (…/ue4ss/Mods/<this mod>/), from where this
-- script was loaded. The files the mod and its native helper exchange live there.
-- Development installs carry dev.txt in that folder, naming a telemetry folder;
-- release packages do not, and then no telemetry is written and no diagnostic
-- switch file is read (every telemetry path below is nil).
local M = {}
local source = (debug.getinfo(1, 'S').source or ''):gsub('^@', '')
M.mod = source:gsub('[/\\][Ss]cripts[/\\][^/\\]+$', '')..'/'
local f = io.open(M.mod..'dev.txt', 'rb')
if f then
    local dir = (f:read('a') or ''):gsub('%s+$', '')
    f:close()
    if dir ~= '' then M.dev = dir:gsub('[/\\]?$', '/') end
end
-- A telemetry file's path, or nil in a release.
function M.telemetry(name) return M.dev and (M.dev..name) or nil end
function M.open(name, mode)
    local path = M.telemetry(name)
    return path and io.open(path, mode) or nil
end
local flags = {}  -- switch-file answers, see M.flag
function M.remove(name)
    local path = M.telemetry(name)
    if path then os.remove(path) end
    flags[name] = nil
end
-- Development installs only, but they are what we measure on: every telemetry
-- write and switch-file check is file work on the game thread, and on the
-- owner's PC (2026-11-19) one write in a hundred took over 47 ms and a check
-- could take 45 ms. So a status file rewritten every tick is written only when
-- its content changes (its timestamp aside) or every HEARTBEAT seconds, and a
-- switch file looked for every tick is looked for at most every FLAG_SECONDS.
-- Releases do neither: they have no telemetry folder.
M.HEARTBEAT = 10
M.FLAG_SECONDS = 5
local written, written_at = {}, {}
-- True when `text` for `key` is what was last written, less than HEARTBEAT
-- seconds ago (skip the write); otherwise notes it as written and returns false.
function M.unchanged(key, text)
    local signature = text:gsub('"timestamp_utc":"[^"]*"', '')
    local now = os.time()
    if written[key] == signature and now - (written_at[key] or 0) < M.HEARTBEAT then return true end
    written[key], written_at[key] = signature, now
    return false
end
-- Whether the switch file `name` exists in the telemetry folder (false in a
-- release). An answer is reused for FLAG_SECONDS; M.remove forgets it.
function M.flag(name)
    local path = M.telemetry(name)
    if not path then return false end
    local now = os.time()
    local known = flags[name]
    if known and now - known.at < M.FLAG_SECONDS then return known.on end
    local f = io.open(path, 'rb')
    if f then f:close() end
    flags[name] = {on = f ~= nil, at = now}
    return f ~= nil
end
-- Write a whole telemetry file atomically (temporary file, then rename).
function M.replace(name, text)
    local path = M.telemetry(name)
    if not path then return end
    local out = io.open(path..'.tmp', 'wb')
    if not out then return end
    out:write(text); out:close()
    os.remove(path); os.rename(path..'.tmp', path)
end
-- A file in the mod's own folder (the mod and helper exchange these).
function M.shared(name) return M.mod..name end
return M
