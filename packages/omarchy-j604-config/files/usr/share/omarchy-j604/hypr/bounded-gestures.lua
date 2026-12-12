-- Bounded per-monitor touchpad gestures for Omarchy Hyprland.
--
-- Replaces the default relative (r-1 / r+1) horizontal swipe bindings so
-- 3-finger swipes stop at the ends of the focused monitor's bar-listed
-- workspace row (slots 1..5, any existing own-block slots 6..10, and any
-- visiting guest workspaces on the monitor) and 4-finger window-move swipes
-- stay clamped within the monitor's 1..10 slot block.

if _G.omarchy_default_gestures == false or not (hl and o and o.workspaces) then
  return
end

if not (o.workspaces.workspace_id and o.workspaces.focus and o.workspaces.move_window) then
  return
end

local SLOTS = 10
local BASE_SLOTS = 5

-- Pre-build per-slot focus and move actions once at config load so swipes
-- reclaim stranded workspaces without allocating new o.bind_expressions entries.
local focus_slot = {}
local move_slot = {}
for slot = 1, SLOTS do
  focus_slot[slot] = o.workspaces.focus(slot)
  move_slot[slot] = o.workspaces.move_window(slot)
end

local function regular(workspace)
  return workspace and not workspace.special and workspace.id and workspace.id > 0
end

local function block_of_id(id)
  return math.floor((id - 1) / SLOTS)
end

local function build_monitor_row(monitor, base, block)
  local row = {}
  for slot = 1, BASE_SLOTS do
    row[#row + 1] = { id = base + slot, slot = slot }
  end

  local own_extra_seen = {}
  local own_extra_slots = {}
  local guest_seen = {}
  local guest_ids = {}

  local workspaces = hl.get_workspaces() or {}
  for _, workspace in ipairs(workspaces) do
    if regular(workspace) then
      local ws_block = block_of_id(workspace.id)
      if ws_block == block then
        local slot = workspace.id - base
        if slot > BASE_SLOTS and slot <= SLOTS and not own_extra_seen[slot] then
          own_extra_seen[slot] = true
          own_extra_slots[#own_extra_slots + 1] = slot
        end
      elseif workspace.monitor and workspace.monitor.name == monitor.name then
        if not guest_seen[workspace.id] then
          guest_seen[workspace.id] = true
          guest_ids[#guest_ids + 1] = workspace.id
        end
      end
    end
  end

  table.sort(own_extra_slots)
  for _, slot in ipairs(own_extra_slots) do
    row[#row + 1] = { id = base + slot, slot = slot }
  end

  table.sort(guest_ids)
  for _, id in ipairs(guest_ids) do
    row[#row + 1] = { id = id, slot = nil }
  end

  return row
end

local function swipe_workspace(step)
  local monitor = hl.get_active_monitor()
  if not monitor then
    return
  end

  local base = o.workspaces.workspace_id(monitor, 1) - 1
  local block = math.floor(base / SLOTS)
  local row = build_monitor_row(monitor, base, block)
  if #row == 0 then
    return
  end

  local active = monitor.active_workspace
  local idx = nil
  if regular(active) then
    for i, entry in ipairs(row) do
      if entry.id == active.id then
        idx = i
        break
      end
    end
  end

  local target = nil
  if idx then
    local target_idx = idx + step
    if target_idx < 1 or target_idx > #row then
      return
    end
    target = row[target_idx]
  else
    target = step > 0 and row[1] or row[#row]
  end

  if target.slot then
    focus_slot[target.slot]()
  else
    hl.dispatch(hl.dsp.focus({ workspace = tostring(target.id) }))
  end
end

local function move_window_swipe(step)
  local window = hl.get_active_window()
  local monitor = hl.get_active_monitor()
  local active = monitor and monitor.active_workspace
  if not window or not monitor or not regular(active) then
    return
  end

  local base = o.workspaces.workspace_id(monitor, 1) - 1
  local block = math.floor(base / SLOTS)

  if block_of_id(active.id) == block then
    local slot = active.id - base
    local target = slot + step
    if target < 1 or target > SLOTS then
      return
    end
    move_slot[target]()
  else
    if step < 0 then
      move_slot[SLOTS]()
    end
  end
end

-- Unset default relative horizontal gestures before registering bounded ones.
hl.gesture({ fingers = 3, direction = "left", action = "unset" })
hl.gesture({ fingers = 3, direction = "right", action = "unset" })
hl.gesture({ fingers = 4, direction = "left", action = "unset" })
hl.gesture({ fingers = 4, direction = "right", action = "unset" })

hl.gesture({ fingers = 3, direction = "left", action = function() swipe_workspace(-1) end })
hl.gesture({ fingers = 3, direction = "right", action = function() swipe_workspace(1) end })
hl.gesture({ fingers = 4, direction = "left", action = function() move_window_swipe(-1) end })
hl.gesture({ fingers = 4, direction = "right", action = function() move_window_swipe(1) end })
