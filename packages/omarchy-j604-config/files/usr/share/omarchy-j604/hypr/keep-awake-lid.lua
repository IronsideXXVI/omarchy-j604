-- Keep-awake lid-close handler for Omarchy Hyprland.
--
-- When keep-awake (Super + Ctrl + I) is active, closing the lid must not
-- lock or turn off the built-in display. Rebinds both generic ACPI and
-- Apple SMC lid-close switches to the packaged keep-awake-aware handler.

if not (o and o.rebind) then
  return
end

local handler = "/usr/libexec/omarchy-j604-lid-close-handler"
o.rebind("switch:on:Lid Switch", nil, handler, { locked = true })
o.rebind("switch:on:Apple SMC power/lid events", nil, handler, { locked = true })
