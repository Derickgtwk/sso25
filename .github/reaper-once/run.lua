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
        local _, nm = reaper.TrackFX_GetParamName (tr, fx, i)
        if seed % 4 == 0 and nm ~= "Bypass" then reaper.TrackFX_SetParamNormalized (tr, fx, i, (seed // 65536 % 1000) / 999) end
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
      reaper.Main_SaveProjectEx (0, file, 8); wait (0.5)
      log ((exists (fmt .. ".rpp") and "PASS" or "FAIL") .. " project saved")
      reaper.Main_openProject ("noprompt:" .. file); wait (3)
      tr = reaper.GetTrack (0, 0)
      if tr and reaper.TrackFX_GetCount (tr) > 0 then compare ("project opened again", tr, 0, set) else log ("FAIL project opened again: no plugin on the track") end
      reaper.Main_SaveProjectEx (0, file, 8); wait (0.3)

      -- the three places of the Leslie rocker, rendered to six channels: the upper keyboard, the lower and the pedal
      -- one after the other, with the Ensemble, the Symphonic Strings and the Choir on (checked by run.sh)
      for _, place in ipairs ({ "line", "external", "internal" }) do
        while reaper.CountTracks (0) > 0 do reaper.DeleteTrack (reaper.GetTrack (0, 0)) end; wait (0.5)
        reaper.InsertTrackAtIndex (0, true); tr = reaper.GetTrack (0, 0)
        reaper.SetMediaTrackInfo_Value (tr, "I_NCHAN", 6); reaper.SetMediaTrackInfo_Value (reaper.GetMasterTrack (0), "I_NCHAN", 6)
        local f = reaper.TrackFX_AddByName (tr, fmt .. ":SSO-25", false, -1); wait (1)
        local _, _, pins = reaper.TrackFX_GetIOSize (tr, f)
        for pin = 0, math.min (pins, 6) - 1 do reaper.TrackFX_SetPinMappings (tr, f, 1, pin, 1 << pin, 0) end
        local byName = {}
        for i = 0, reaper.TrackFX_GetNumParams (tr, f) - 1 do local _, nm = reaper.TrackFX_GetParamName (tr, f, i); byName[nm] = i end
        local missing = ""
        local function set1 (nm, v) if byName[nm] then reaper.TrackFX_SetParamNormalized (tr, f, byName[nm], v) else missing = missing .. " [" .. nm .. "]" end end
        set1 ("Leslie (Internal/External/Line)", place == "line" and 1 or place == "external" and 0.5 or 0)
        set1 ("Swell Flute 8'", 1); set1 ("Great Melodia 8'", 1); set1 ("Pedal Bourdon 16'", 1)
        set1 ("Ensemble", 0.5); set1 ("Symphonizers", 1); set1 ("Choir: Upper Choir (D575)", 1); set1 ("Choir: Lower Choir (D575)", 1)
        set1 ("Strings Model", 1); set1 ("Symphonic Strings Viola 8' (Upper) (H25-4)", 1); set1 ("Symphonic Strings Viola 8' (Lower) (H25-4)", 1)
        if place == "external" then set1 ("Pan Swell", 0); set1 ("Pan Great", 1) end
        wait (0.5)
        for ch = 0, 2 do
          local at = 3 * ch; local item = reaper.CreateNewMIDIItemInProj (tr, at, at + 3, false); local take = reaper.GetActiveTake (item)
          for _, note in ipairs (ch == 2 and { 41 } or { 60, 64, 67 }) do
            reaper.MIDI_InsertNote (take, false, false, reaper.MIDI_GetPPQPosFromProjTime (take, at + 0.1), reaper.MIDI_GetPPQPosFromProjTime (take, at + 1.9), ch, note, 100, false)
          end
          reaper.MIDI_Sort (take)
        end
        reaper.GetSetProjectInfo_String (0, "RENDER_FILE", out, true); reaper.GetSetProjectInfo_String (0, "RENDER_PATTERN", "places_" .. fmt .. "_" .. place, true)
        reaper.GetSetProjectInfo (0, "RENDER_SETTINGS", 0, true); reaper.GetSetProjectInfo (0, "RENDER_BOUNDSFLAG", 1, true); reaper.GetSetProjectInfo (0, "RENDER_SRATE", 48000, true)
        reaper.GetSetProjectInfo (0, "RENDER_CHANNELS", 6, true); reaper.GetSetProjectInfo_String (0, "RENDER_FORMAT", "evaw", true)
        reaper.Main_OnCommand (42230, 0); wait (0.5)
        log ((missing == "" and "INFO " or "FAIL ") .. place .. ": " .. pins .. " output pins" .. (missing == "" and "" or ", controls not found:" .. missing))
        reaper.Main_SaveProjectEx (0, file, 8); wait (0.3)
      end
      -- REAPER adds an undo point of its own some time after a script moved controls, and then asks to save:
      -- save until it has nothing left to ask
      -- (and who keeps it changed: with the plugin on the track, with the track gone)
      wait (2); local txt = ""
      for i = 1, 3 do reaper.Main_SaveProjectEx (0, file, 8); txt = txt .. " saved " .. reaper.IsProjectDirty (0); wait (0.5); txt = txt .. ", 0.5 s " .. reaper.IsProjectDirty (0); wait (3); txt = txt .. ", 3.5 s " .. reaper.IsProjectDirty (0) .. ";" end
      log ("INFO project changed after saving, plugin untouched:" .. txt)
      reaper.TrackFX_SetParamNormalized (reaper.GetTrack (0, 0), 0, 3, 1); wait (1); log ("INFO after one control moved: " .. reaper.IsProjectDirty (0))
      reaper.Main_SaveProjectEx (0, file, 8); wait (2); txt = "" .. reaper.IsProjectDirty (0)
      while reaper.CountTracks (0) > 0 do reaper.DeleteTrack (reaper.GetTrack (0, 0)) end; wait (1)
      reaper.Main_SaveProjectEx (0, file, 8); wait (2); log ("INFO saved again: " .. txt .. ", saved with no track: " .. reaper.IsProjectDirty (0))
      if reaper.IsProjectDirty (0) ~= 0 then reaper.Main_OnCommand (40859, 0); wait (1) end   -- a tab of its own for the next format, no question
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
