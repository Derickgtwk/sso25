-- One plugin format per pass, in the real REAPER: load, play, window opened and closed, undo, offline and
-- back, project saved, rendered, closed, opened again, every parameter compared.
local out = os.getenv ("SSO_OUT")
local formats = {}
for f in (os.getenv ("SSO_FORMATS") or "VST3,CLAP"):gmatch ("[^,]+") do formats[#formats + 1] = f end
local logf = io.open (out .. "/result.txt", "w")
local function log (s) logf:write (string.format ("%7.1f  %s\n", reaper.time_precise() - (T0 or 0), s)); logf:flush() end
T0 = reaper.time_precise()
local function audio() local _, m = reaper.GetAudioDeviceInfo ("MODE", ""); return tostring (m) .. ", running " .. reaper.Audio_IsRunning() end
log ("REAPER " .. reaper.GetAppVersion() .. ", audio " .. audio())

local function mark (name) local f = io.open (out .. "/" .. name, "w"); if f then f:write ("x"); f:close() end end
local function exists (name) local f = io.open (out .. "/" .. name, "r"); if f then f:close(); return true end return false end

local function readAll (tr, fx)
  local t = {}
  for i = 0, reaper.TrackFX_GetNumParams (tr, fx) - 1 do t[i] = reaper.TrackFX_GetParamNormalized (tr, fx, i) end
  return t
end
local function compare (what, tr, fx, a)
  local b, n, first = readAll (tr, fx), 0, ""
  for i, v in pairs (a) do
    if b[i] == nil or math.abs (b[i] - v) > 0.0005 then
      n = n + 1
      if n <= 6 then local _, nm = reaper.TrackFX_GetParamName (tr, fx, i); first = first .. string.format (" [%s %.4f -> %s]", nm, v, tostring (b[i])) end
    end
  end
  log ((n == 0 and "PASS " or "FAIL ") .. what .. ": " .. n .. " of " .. (#a + 1) .. " parameters differ" .. first)
end

local co = coroutine.create (function()
  local function wait (s) local t = reaper.time_precise() + s; while reaper.time_precise() < t do coroutine.yield() end end
  wait (2)
  for _, fmt in ipairs (formats) do
    log ("== " .. fmt)
    reaper.Main_OnCommand (40023, 0)  -- new project
    wait (0.5)
    reaper.SetCurrentBPM (0, 120, false)
    reaper.InsertTrackAtIndex (0, true)
    local tr = reaper.GetTrack (0, 0)
    local t = reaper.time_precise()
    local fx = reaper.TrackFX_AddByName (tr, fmt .. ":SSO-25", false, -1)
    if fx < 0 then log ("FAIL " .. fmt .. " not found by REAPER") else
      local _, nm = reaper.TrackFX_GetFXName (tr, fx)
      log (string.format ("PASS loaded %s in %.2f s, %d parameters", nm, reaper.time_precise() - t, reaper.TrackFX_GetNumParams (tr, fx)))
      -- a chord of 8 s
      local item = reaper.CreateNewMIDIItemInProj (tr, 0, 8, false)
      local take = reaper.GetActiveTake (item)
      for k, note in ipairs ({ 60, 64, 67, 72 }) do
        reaper.MIDI_InsertNote (take, false, false, reaper.MIDI_GetPPQPosFromProjTime (take, 0.2 * k), reaper.MIDI_GetPPQPosFromProjTime (take, 7), 0, note, 100, false)
      end
      reaper.MIDI_Sort (take)
      -- the window
      reaper.TrackFX_Show (tr, fx, 3); wait (6)
      mark ("shot_" .. fmt .. ".ready"); local t1 = reaper.time_precise(); while not exists ("shot_" .. fmt .. ".done") and reaper.time_precise() - t1 < 25 do coroutine.yield() end
      for i = 1, 4 do reaper.TrackFX_Show (tr, fx, 2); wait (0.5); reaper.TrackFX_Show (tr, fx, 3); wait (1.2) end
      log (reaper.TrackFX_GetFloatingWindow (tr, fx) and "PASS window opened and closed 4 times" or "FAIL no floating window")
      -- playing, with the window open
      reaper.SetEditCurPos (0, false, false); reaper.OnPlayButton(); local pk = 0
      local t2 = reaper.time_precise(); while reaper.time_precise() - t2 < 5 do pk = math.max (pk, reaper.Track_GetPeakInfo (tr, 0)); coroutine.yield() end
      reaper.OnStopButton(); log ((pk > 0.001 and "PASS" or "FAIL") .. string.format (" plays: peak %.4f, play position %.2f", pk, reaper.GetPlayPosition()))
      -- parameters moved by the DAW
      local n = reaper.TrackFX_GetNumParams (tr, fx); local seed = 7
      for i = 0, n - 4 do   -- the last three are REAPER's own (bypass, wet, delta)
        seed = (seed * 1103515245 + 12345) % 2147483648
        if seed % 4 == 0 then reaper.TrackFX_SetParamNormalized (tr, fx, i, (seed // 65536 % 1000) / 999) end
      end
      wait (1.5)
      local set = readAll (tr, fx)
      -- one control moved with the sound device closed, read again with it closed and open
      reaper.Audio_Quit(); wait (0.5)
      local before = set[3]; reaper.TrackFX_SetParamNormalized (tr, fx, 3, 1 - before); wait (1.5)
      local closed = reaper.TrackFX_GetParamNormalized (tr, fx, 3); reaper.Audio_Init(); wait (1.5)
      log (string.format ("INFO sound device closed: control set %.0f -> %.0f, reads %.0f; opened again: %.0f (%s)", before, 1 - before, closed, reaper.TrackFX_GetParamNormalized (tr, fx, 3), audio()))
      set = readAll (tr, fx)
      -- the DAW's own preset list, on a copy
      do
        local c = reaper.TrackFX_AddByName (tr, fmt .. ":SSO-25", false, -1); wait (0.5)
        local idx, count = reaper.TrackFX_GetPresetIndex (tr, c); local a = readAll (tr, c); local txt = ""
        for _, want in ipairs ({ 0, 5, 0, count - 1 }) do
          if count > want and want >= 0 then
            reaper.TrackFX_SetPresetByIndex (tr, c, want); wait (0.8)
            local b, m = readAll (tr, c), 0; for i, v in pairs (a) do if math.abs (b[i] - v) > 0.0005 then m = m + 1 end end
            local _, nm = reaper.TrackFX_GetPreset (tr, c, ""); txt = txt .. string.format ("; %d '%s' moved %d", want, nm, m); a = b
          end
        end
        log ("INFO preset list: " .. count .. " entries, at " .. idx .. txt); reaper.TrackFX_Delete (tr, c); wait (0.3)
      end
      -- offline (REAPER unloads the plugin) and back
      reaper.TrackFX_SetOffline (tr, fx, true); wait (1); reaper.TrackFX_SetOffline (tr, fx, false); wait (1.5)
      compare ("offline and back", tr, fx, set)
      -- deleted with its window open, and undone
      reaper.TrackFX_Show (tr, fx, 3); wait (1)
      reaper.Undo_BeginBlock(); reaper.TrackFX_Delete (tr, fx); reaper.Undo_EndBlock ("delete SSO-25", -1); wait (1)
      reaper.Undo_DoUndo2 (0); wait (2); tr = reaper.GetTrack (0, 0)
      compare ("deleted and undone", tr, 0, set)
      -- a second copy next to it, both windows
      local fx2 = reaper.TrackFX_AddByName (tr, fmt .. ":SSO-25", false, -1); reaper.TrackFX_Show (tr, 0, 3); reaper.TrackFX_Show (tr, fx2, 3); wait (3)
      mark ("shot_" .. fmt .. "_two.ready"); t1 = reaper.time_precise(); while not exists ("shot_" .. fmt .. "_two.done") and reaper.time_precise() - t1 < 25 do coroutine.yield() end
      reaper.TrackFX_Delete (tr, fx2); wait (0.5); compare ("second copy added and deleted", tr, 0, set)
      -- render, save, open again
      reaper.TrackFX_Show (tr, 0, 2)
      reaper.GetSetProjectInfo_String (0, "RENDER_FILE", out, true); reaper.GetSetProjectInfo_String (0, "RENDER_PATTERN", "render_" .. fmt, true)
      reaper.GetSetProjectInfo (0, "RENDER_SETTINGS", 0, true); reaper.GetSetProjectInfo (0, "RENDER_BOUNDSFLAG", 1, true); reaper.GetSetProjectInfo (0, "RENDER_SRATE", 48000, true)
      reaper.GetSetProjectInfo (0, "RENDER_CHANNELS", 2, true); reaper.GetSetProjectInfo_String (0, "RENDER_FORMAT", "evaw", true)
      reaper.Main_OnCommand (42230, 0); wait (1)
      log ((exists ("render_" .. fmt .. ".wav") and "PASS" or "FAIL") .. " rendered to a file")
      local file = out .. "/" .. fmt .. ".rpp"
      reaper.Main_SaveProjectEx (0, file, 0); wait (0.5)
      log ((exists (fmt .. ".rpp") and "PASS" or "FAIL") .. " project saved")
      reaper.Main_openProject ("noprompt:" .. file); wait (3)
      tr = reaper.GetTrack (0, 0)
      if tr and reaper.TrackFX_GetCount (tr) > 0 then compare ("project opened again", tr, 0, set) else log ("FAIL project opened again: no plugin on the track") end
      reaper.Main_SaveProjectEx (0, file, 0); wait (0.3)
    end
  end
  log ("END"); mark ("finished"); wait (1); reaper.Main_OnCommand (40004, 0)
end)
local function loop()
  local ok, err = coroutine.resume (co)
  if not ok then log ("FAIL script: " .. tostring (err)); mark ("finished"); return end
  if coroutine.status (co) ~= "dead" then reaper.defer (loop) end
end
loop()
