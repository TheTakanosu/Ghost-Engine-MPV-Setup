-- The gap between two songs. Opening a YouTube song means ytdl_hook asking
-- yt-dlp for its stream, ~2.5 s every time, and the song after this one
-- waited for it after this one ended (measured 2.6-2.7 s, Batin 2026-12-05;
-- mpv's prefetch-playlist made no difference: it does not run the hooks).
-- Here yt-dlp is asked while this song still plays, and when the next one
-- opens its stream is handed to mpv directly: ytdl_hook leaves a googlevideo
-- address alone (it is not on its include list), so nothing waits.
--
-- Only for a song list played as sound, the one case with a single stream
-- and the format ghost.lua set for the list (no file-local format on that
-- entry). Anything else, an answer that no longer fits (another format,
-- other yt-dlp options, an address about to expire) or none at all, and the
-- song opens as it always did. If the address fails, ytdl_hook's on_load_fail
-- and ghost.lua's retry take it from there, and the retry asks yt-dlp again.
local utils = require 'mp.utils'

local YTDLP = mp.find_config_file("yt-dlp.exe") or "yt-dlp"
local AFTER = 4          -- seconds into a song before the next one is asked for
local KEEP = 6           -- answers kept at most
local SAFE = 120         -- seconds an address must still be good for

local ready = {}         -- video id -> answer
local order = {}         -- ids in the order they were answered
local asking = {}        -- video id -> true while yt-dlp runs
local waiting = {}       -- video id -> what to do when its answer comes (a song opened meanwhile)
local timer = nil
local watched = nil      -- the next entry as last seen, to notice the queue changing it

local ID = string.rep("[%w_-]", 11)

local function video_id(url)
    url = url or ""
    return url:match("^ytdl://(" .. ID .. ")$")
        or url:match("^https?://[%w%.]*youtube%.com/watch%?.-v=(" .. ID .. ")")
        or url:match("^https?://youtu%.be/(" .. ID .. ")")
end

local function raw_options()
    return utils.format_json(mp.get_property_native("options/ytdl-raw-options") or {})
end

-- A song list, played as sound: not switched to videos, not this one song's
-- "Mini video". ghost.lua sets no file-local format for these.
local function songs_as_sound(path)
    if mp.get_property_native("user-data/ghost/audio") ~= true then return false end
    if mp.get_property_native("user-data/ghost/video-mode") == true then return false end
    local once = mp.get_property_native("user-data/ghost/video-once")
    if type(once) == "string" and once ~= "" and once == path then return false end
    return true
end

local function keep(id, answer)
    if not ready[id] then table.insert(order, id) end
    ready[id] = answer
    while #order > KEEP do
        ready[table.remove(order, 1)] = nil
    end
end

local function ask(id)
    if ready[id] or asking[id] then return end
    local format = mp.get_property("options/ytdl-format", "")
    if format == "" or format == "ytdl" then return end
    local raw = mp.get_property_native("options/ytdl-raw-options") or {}
    local command = {YTDLP, "--no-warnings", "-J", "--flat-playlist", "--no-playlist", "--format", format}
    for param, arg in pairs(raw) do
        table.insert(command, "--" .. param)
        if arg ~= "" or param == "proxy" then table.insert(command, arg) end
    end
    table.insert(command, "--")
    table.insert(command, "https://www.youtube.com/watch?v=" .. id)
    asking[id] = true
    local options = raw_options()
    mp.command_native_async({
        name = "subprocess",
        args = command,
        capture_stdout = true,
        capture_stderr = true,
        playback_only = false,
    }, function(ok, result)
        asking[id] = nil
        local after = waiting[id]
        waiting[id] = nil
        local json = ok and result and result.status == 0 and utils.parse_json(result.stdout or "")
        if type(json) ~= "table" then
            mp.msg.verbose("prefetch: no answer for " .. id)
            if after then after() end
            return
        end
        -- One stream over https only: a merged video+audio pick, a live
        -- stream or a fragmented one is ytdl_hook's to put together.
        local url = json.url
        if type(url) ~= "string" or not url:find("^https://") or json.requested_formats
                or json.is_live or json.fragments then
            mp.msg.verbose("prefetch: " .. id .. " is not a single stream, left to ytdl_hook")
            if after then after() end
            return
        end
        keep(id, {
            url = url,
            expire = tonumber(url:match("[?&]expire=(%d+)")),
            format = format,
            options = options,
            headers = json.http_headers,
            json = json,
        })
        mp.msg.verbose("prefetch: " .. id .. " ready")
        if after then after() end
    end)
end

-- The entry after the playing one; after the last, the first when the list
-- loops (Ghost's lists do, loop-playlist=inf).
local function next_entry()
    local pos = mp.get_property_number("playlist-playing-pos", -1)
    local count = mp.get_property_number("playlist-count", 0)
    if pos < 0 or count < 2 then return nil end
    local next_pos = pos + 1
    if next_pos >= count then
        if mp.get_property("loop-playlist", "no") == "no" then return nil end
        next_pos = 0
    end
    return next_pos, mp.get_property("playlist/" .. next_pos .. "/filename")
end

-- Asks for the next entry: a YouTube address at once, a search through
-- songmatch.lua, which answers with ghost-upcoming once it has the video.
local function ask_next()
    if not songs_as_sound(mp.get_property("path", "")) then return end
    local next_pos, filename = next_entry()
    watched = filename
    if not next_pos then return end
    local id = video_id(filename)
    if id then
        ask(id)
    elseif (filename or ""):find("^ytdl://ytsearch") then
        mp.commandv("script-message", "ghost-resolve-next", tostring(next_pos))
    end
end

-- A plain YouTube entry is asked for a few seconds into the song, after its
-- own opening has settled; a search is asked for once songmatch.lua has
-- found its video (ghost-upcoming).
mp.register_event("file-loaded", function()
    if timer then timer:kill() end
    watched = nil
    timer = mp.add_timeout(AFTER, function()
        timer = nil
        ask_next()
    end)
end)

-- The queue (Play next, Add to queue), a shuffle or a reorder can put
-- another song next after it was asked for: looked at every few seconds
-- (one property read), and the new one asked for.
mp.add_periodic_timer(3, function()
    if timer or mp.get_property_native("idle-active") then return end
    local _, filename = next_entry()
    if filename ~= watched then ask_next() end
end)

mp.register_script_message("ghost-upcoming", function(pos, url)
    local next_pos = next_entry()
    if tonumber(pos) ~= next_pos then return end
    if not songs_as_sound(mp.get_property("path", "")) then return end
    local id = video_id(url)
    if id then ask(id) end
end)

local TAGS = {
    title = "title", artist = "artist", album = "album", album_artist = "album_artist",
    composer = "composer", upload_date = "date", genre = "genre", series = "series",
    track = "title", track_number = "track", uploader = "uploader", channel_url = "channel_url",
}
local tags = nil

-- 9: after songmatch.lua (8) has put the video's address in place of a
-- search, before ytdl_hook (10) would ask yt-dlp for it. ghost.lua's hook at
-- 9 sets a file-local format only for videos, which are left alone here, so
-- the two do not depend on each other's order.
local use

mp.add_hook("on_load", 9, function(hook)
    tags = nil
    local path = mp.get_property("path", "")
    if path:lower():match("%.m3u8?$") then return end
    local id = video_id(mp.get_property("stream-open-filename", ""))
    if not id then return end
    -- Skipped to before its answer came: that answer is waited for (it is
    -- already on its way) rather than asking yt-dlp a second time.
    if not ready[id] and asking[id] and songs_as_sound(path) then
        hook:defer()
        local done = false
        local function go()
            if done then return end
            done = true
            use(id, path)
            hook:cont()
        end
        waiting[id] = go
        mp.add_timeout(8, go)
        return
    end
    use(id, path)
end)

function use(id, path)
    local answer = ready[id]
    if not answer then return end
    ready[id] = nil
    for i, kept in ipairs(order) do
        if kept == id then table.remove(order, i) break end
    end
    if not songs_as_sound(path) then return end
    if answer.format ~= mp.get_property("options/ytdl-format", "") or answer.options ~= raw_options() then
        mp.msg.verbose("prefetch: " .. id .. " was asked for with other options, left to ytdl_hook")
        return
    end
    if answer.expire and answer.expire < os.time() + SAFE then
        mp.msg.verbose("prefetch: " .. id .. "'s address has run out, left to ytdl_hook")
        return
    end

    -- As ytdl_hook would have: its headers, its title, its tags.
    local headers = answer.headers or {}
    if headers["User-Agent"] then
        mp.set_property("file-local-options/user-agent", headers["User-Agent"])
    end
    local fields = {}
    for _, name in ipairs({"Cookie", "Referer", "X-Forwarded-For"}) do
        if headers[name] then table.insert(fields, name .. ": " .. headers[name]) end
    end
    if #fields > 0 then
        mp.set_property_native("file-local-options/http-header-fields", fields)
    end
    local json = answer.json
    tags = {}
    for key, name in pairs(TAGS) do
        local value = json[key]
        if value ~= nil and value ~= "" and type(value) ~= "table" then tags[name] = tostring(value) end
    end
    mp.set_property("stream-open-filename", answer.url)
    mp.msg.info("prefetch: " .. id .. " opened from its answer, no wait")
end

mp.add_hook("on_preloaded", 11, function()
    if not tags then return end
    for name, value in pairs(tags) do
        mp.set_property("metadata/by-key/" .. name, value)
    end
    tags = nil
end)
