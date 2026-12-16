-- L.U.P.P: toggle A/B from anywhere in REAPER
-- Actions > Show action list > New action > Load ReaScript..., then give it a shortcut.
-- Looks for L.U.P.P on the master track, then in the monitoring FX chain.

local function find_lupp(track)
  local count = reaper.TrackFX_GetCount(track)
  for i = 0, count - 1 do
    local _, name = reaper.TrackFX_GetFXName(track, i, "")
    if name:find("L.U.P.P", 1, true) then return i end
  end
  -- monitoring FX live at 0x1000000 + index on the master track
  local rec = reaper.TrackFX_GetRecCount(track)
  for i = 0, rec - 1 do
    local idx = 0x1000000 + i
    local _, name = reaper.TrackFX_GetFXName(track, idx, "")
    if name:find("L.U.P.P", 1, true) then return idx end
  end
  return nil
end

local master = reaper.GetMasterTrack(0)
local fx = find_lupp(master)
if not fx then
  reaper.ShowMessageBox("Hittade inget L.U.P.P på master-spåret.", "L.U.P.P", 0)
  return
end

local params = reaper.TrackFX_GetNumParams(master, fx)
for p = 0, params - 1 do
  local _, pname = reaper.TrackFX_GetParamName(master, fx, p, "")
  if pname == "A/B" then
    local v = reaper.TrackFX_GetParamNormalized(master, fx, p)
    reaper.TrackFX_SetParamNormalized(master, fx, p, v > 0.5 and 0 or 1)
    break
  end
end
reaper.defer(function() end) -- no undo point
