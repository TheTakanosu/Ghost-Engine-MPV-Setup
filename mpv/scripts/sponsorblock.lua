-- SponsorBlock: skips the parts of a video its community marked (a sponsor,
-- and if asked an intro, an outro, a reminder to subscribe; in songs the
-- parts that are not music).
--
-- The app finds the parts (it asks SponsorBlock by the first 4 characters
-- of the video ID's SHA-256, never by the ID) and hands them over as
--   user-data/ghost/skip-segments = {"id": "<video id>", "segments": [[start, end, "category"], ...]}
-- This script does the skipping on time, as only mpv knows the position to
-- the moment, and tells the app what it skipped:
--   user-data/ghost/skipped = {"n": <count>, "category": "...", "start": s, "stop": e}
-- The app's Undo writes user-data/ghost/skip-undo = "<start>|<n>": the part
-- is played from its start and not skipped again.
--
-- Each part is skipped once: seeking back into it means it is wanted.

local utils = require "mp.utils"

local parts = {}
local count = 0

-- The video playing: its own link, or the one songmatch.lua picked for a
-- song searched by name.
local function current_id()
    -- Native: get_property gives a user-data string JSON-quoted, so an
    -- empty one read as '""' and hid the path.
    local source = mp.get_property_native("user-data/ghost/source")
    if type(source) ~= "string" or source == "" then
        source = mp.get_property("path", "")
    end
    return string.match(source, "[?&]v=([%w_-]+)")
        or string.match(source, "youtu%.be/([%w_-]+)")
        or string.match(source, "/shorts/([%w_-]+)")
end

local function load(json)
    parts = {}
    if not json or json == "" then
        return
    end
    local given = utils.parse_json(json)
    if type(given) ~= "table" or type(given.segments) ~= "table" then
        return
    end
    -- Parts of the last video arriving after the next one started.
    if given.id ~= current_id() then
        return
    end
    for _, s in ipairs(given.segments) do
        local start, stop = tonumber(s[1]), tonumber(s[2])
        if start and stop and stop - start >= 1 then
            parts[#parts + 1] = {start = start, stop = stop, category = tostring(s[3] or "sponsor")}
        end
    end
end

-- "native": as "string" mpv hands a user-data string over JSON-quoted
-- ("\"{...}\""), which parse_json reads as a string, not the table.
mp.observe_property("user-data/ghost/skip-segments", "native", function(_, value)
    load(type(value) == "string" and value or nil)
end)

-- A new file: nothing to skip until the app says so for it.
mp.register_event("start-file", function() parts = {} end)

mp.observe_property("time-pos", "number", function(_, pos)
    if not pos or #parts == 0 then
        return
    end
    for _, part in ipairs(parts) do
        -- Not the last half second: a seek there lands past the end anyway.
        if not part.done and pos >= part.start and pos < part.stop - 0.5 then
            part.done = true
            -- A part that runs to the end (an outro) seeks to the end: the
            -- list goes on, or a video's end card shows, as at its own end.
            mp.commandv("seek", tostring(part.stop), "absolute")
            count = count + 1
            mp.set_property("user-data/ghost/skipped", utils.format_json({
                n = count, category = part.category, start = part.start, stop = part.stop,
            }))
            return
        end
    end
end)

mp.observe_property("user-data/ghost/skip-undo", "native", function(_, value)
    local start = tonumber(string.match(type(value) == "string" and value or "", "^([%d%.]+)|"))
    if not start then
        return
    end
    for _, part in ipairs(parts) do
        if math.abs(part.start - start) < 0.01 then
            part.done = true
            mp.commandv("seek", tostring(part.start), "absolute")
            return
        end
    end
end)
