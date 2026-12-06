-- ==========================================
-- GHOST ENGINE - STREAM HEALER
-- ==========================================
-- YouTube sends a video's picture and its sound as two streams. Now and then
-- the picture's connection ends early and mpv takes that for the end of the
-- video: the sound plays on and the picture stays on its last frame (seen on
-- 2026-11-07: the picture "ended" at 18:06 of a 32:21 video, the sound was
-- downloaded to the end).
--
-- The sound's stream does the same after a long pause: the connection
-- YouTube kept open times out, the ten seconds or so already buffered play,
-- then the picture goes on in silence (Batin, 2026-12-05). Both are healed
-- alike, and after a pause of more than ten minutes the streams are asked
-- for again as playing resumes, before the buffer runs out.
--
-- When playback passes the point where a stream stopped, long
-- before the video's end, the buffers are dropped and the same moment is
-- sought: the picture's stream is asked for again and the video goes on
-- from there. At most once every 20 seconds, so a stream that keeps failing
-- does not keep the player seeking.

local mp = require 'mp'
local msg = require 'mp.msg'

local last_heal = -100

local function check()
    if mp.get_property_bool('pause') or mp.get_property_bool('seeking') or
       mp.get_property_bool('user-data/ghost/live') then
        return   -- a stream on air has no end to stop short of
    end
    local vid = mp.get_property('vid')
    if not vid or vid == 'no' then
        return   -- a song as sound only
    end
    local path = mp.get_property('path', '')
    if not (path:find('^https?://') or path:find('^ytdl://')) then
        return   -- a file on disk does not lose its connection
    end
    local duration = mp.get_property_number('duration')
    local pos = mp.get_property_number('time-pos')
    local state = mp.get_property_native('demuxer-cache-state')
    if not duration or not pos or not state or not state['eof'] then
        return
    end
    for _, stream in ipairs(state['ts-per-stream'] or {}) do
        local stop = stream['cache-end']
        local kind = stream['type']
        if (kind == 'video' or kind == 'audio') and stop and stop < duration - 3 and pos > stop + 1 then
            local now = mp.get_time()
            if now - last_heal < 20 then
                return
            end
            last_heal = now
            msg.warn(string.format('%s stream stopped at %.1f of %.1f, playing at %.1f: asking for it again',
                                   kind, stop, duration, pos))
            mp.commandv('drop-buffers')
            mp.commandv('seek', string.format('%.3f', pos), 'absolute+exact')
            return
        end
    end
end

mp.add_periodic_timer(2, check)

local paused_at = nil
mp.observe_property('pause', 'bool', function(_, paused)
    if paused then
        paused_at = mp.get_time()
        return
    end
    local since = paused_at
    paused_at = nil
    if not since or mp.get_time() - since < 600 then
        return
    end
    -- A stream on air is not healed this way: its HLS segments are each
    -- asked for on their own, so nothing timed out, and dropping the buffers
    -- made the player reread the playlist with the picture still for some
    -- 9 s while the timeline's end ran on: its handle slid back, then it
    -- jumped to what was on air (Batin, 2026-12-07; measured after 11 min
    -- paused). It goes on from where it was paused, "Go live" shown, as
    -- YouTube's does. Only past the hour or so YouTube keeps of it, when
    -- that moment is gone, it is opened again at what is on air.
    if mp.get_property_bool('user-data/ghost/live') then
        if mp.get_time() - since > 45 * 60 then
            msg.info(string.format('resumed a live stream after %.0f s paused: opening it again at what is on air',
                                   mp.get_time() - since))
            mp.commandv('playlist-play-index', 'current')
        end
        return
    end
    local vid = mp.get_property('vid')
    local path = mp.get_property('path', '')
    local pos = mp.get_property_number('time-pos')
    if not vid or vid == 'no' or not pos or mp.get_property_bool('seeking') or
       not (path:find('^https?://') or path:find('^ytdl://')) then
        return
    end
    msg.info(string.format('resumed after %.0f s paused: asking for the streams again at %.1f',
                           mp.get_time() - since, pos))
    last_heal = mp.get_time()
    mp.commandv('drop-buffers')
    mp.commandv('seek', string.format('%.3f', pos), 'absolute+exact')
end)
