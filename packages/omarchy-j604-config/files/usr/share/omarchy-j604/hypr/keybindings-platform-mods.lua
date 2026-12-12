-- Platform modifier labels for the Omarchy keybindings menu.
--
-- Places /usr/lib/omarchy-j604/bin ahead of Omarchy's own bin directory in
-- Hyprland's session PATH while preserving default/hypr/envs.lua ordering.

if not (hl and hl.env) then
  return
end

local j604_bin = "/usr/lib/omarchy-j604/bin"
local omarchy_path = os.getenv("OMARCHY_PATH")
if not omarchy_path or omarchy_path == "" then
  omarchy_path = "/usr/share/omarchy"
end
local omarchy_bin = omarchy_path .. "/bin"

local current_path = os.getenv("PATH")
if not current_path or current_path == "" then
  current_path = "/usr/local/bin:/usr/bin"
end

local kept = {}
for entry in current_path:gmatch("[^:]+") do
  if entry ~= j604_bin and entry ~= omarchy_bin then
    table.insert(kept, entry)
  end
end

table.insert(kept, 1, omarchy_bin)
table.insert(kept, 1, j604_bin)
hl.env("PATH", table.concat(kept, ":"))
