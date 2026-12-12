# Prepend the J604 wrapper directory for login shells so terminal
# invocations of omarchy-menu-keybindings match the Hyprland session.
if [ -d /usr/lib/omarchy-j604/bin ]; then
  case ":${PATH:-}:" in
    *:/usr/lib/omarchy-j604/bin:*) ;;
    *) PATH="/usr/lib/omarchy-j604/bin${PATH:+:$PATH}" ;;
  esac
  export PATH
fi
