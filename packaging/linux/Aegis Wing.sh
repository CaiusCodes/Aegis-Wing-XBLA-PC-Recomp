#!/usr/bin/env bash
# Aegis Wing XBLA PC Recomp - Linux start script.
#
# First run (or --setup): imports the game data from your own Xbox 360 Aegis Wing package
# (title ID 5841083C) into resources/assets, then starts the game. Later runs start the game
# at once. The import is done by resources/runtime/aegis_wing_setup, which runs the same checks
# as the Windows launcher; your package is only read, never changed.
#
#   ./"Aegis Wing.sh"                       start (import first if needed)
#   ./"Aegis Wing.sh" --setup [package]     import again (from <package>, or pick one)
#   ./"Aegis Wing.sh" --package <package>   import from <package> if needed, then start
#   ./"Aegis Wing.sh" --prepare [--package=<package>]
#                                           RecompLauncher's setup step: import only, no
#                                           dialogs, "progress" lines on stdout
#
# Under RecompLauncher (recomplauncher.json) --prepare imports once; after that (and after
# every update that keeps the game's PC menus) it prints "progress 1 Already built" and needs
# no package. <package> may also be the folder of extracted game files (with default.xex).
#
# Other arguments go to the game. Steam Deck / Steam: add this file as a non-Steam game;
# no Proton is needed.

set -u
HERE="$(cd "$(dirname "$(readlink -f "${BASH_SOURCE[0]}")")" && pwd)"
RUNTIME="$HERE/resources/runtime"
GAME="$RUNTIME/Aegis Wing"
SETUP="$RUNTIME/aegis_wing_setup"
TITLE="Aegis Wing"
NL=$'\n'
PREPARE=0  # --prepare: RecompLauncher's setup step, which shows what we print

have_desktop() { [ -n "${DISPLAY:-}${WAYLAND_DISPLAY:-}" ]; }

say() {  # say error|msgbox TEXT: a message box when a desktop is there, else the terminal
  local kind="$1"; shift
  if [ "$PREPARE" = 1 ]; then printf '%s\n' "$*"; return; fi
  if command -v kdialog >/dev/null 2>&1 && have_desktop; then
    kdialog --title "$TITLE" "--$kind" "$*" 2>/dev/null && return
  elif command -v zenity >/dev/null 2>&1 && have_desktop; then
    local z=--info; [ "$kind" = error ] && z=--error
    zenity --title="$TITLE" "$z" --no-markup --text="$*" 2>/dev/null && return
  fi
  echo "$TITLE: $*" >&2
}

pick_package() {  # a file chooser; prints the chosen path
  local prompt="Select your Aegis Wing Xbox 360 package"
  if command -v kdialog >/dev/null 2>&1 && have_desktop; then
    kdialog --title "$prompt" --getopenfilename "$HOME" 2>/dev/null
  elif command -v zenity >/dev/null 2>&1 && have_desktop; then
    zenity --title="$prompt" --file-selection --filename="$HOME/" 2>/dev/null
  fi
}

run_setup() {  # run_setup [package or folder]: the import, with a progress window when possible
  local rc messages
  mkdir -p "$RUNTIME/logs"
  if command -v zenity >/dev/null 2>&1 && have_desktop; then
    messages="$(mktemp)"
    "$SETUP" --progress "$@" 2>"$messages" |
      zenity --progress --title="$TITLE" --text="Importing your game data..." --percentage=0 \
        --auto-close --no-cancel 2>/dev/null
    rc=${PIPESTATUS[0]}
    if [ "$rc" != 0 ]; then say error "$(cat "$messages")"; fi
    rm -f "$messages"
  else
    "$SETUP" "$@"
    rc=$?
    if [ "$rc" != 0 ] && have_desktop; then say error "The import did not finish. See resources/runtime/logs/setup.log."; fi
  fi
  return "$rc"
}

setup=0 package=""
args=()
while [ $# -gt 0 ]; do
  case "$1" in
    --setup) setup=1; if [ $# -gt 1 ] && [ "${2#--}" = "$2" ]; then package="$2"; shift; fi ;;
    --package) package="${2:-}"; [ $# -gt 1 ] && shift ;;
    --package=*) package="${1#--package=}" ;;
    --prepare) PREPARE=1 ;;
    *) args+=("$1") ;;
  esac
  shift
done

if [ ! -x "$GAME" ] || [ ! -x "$SETUP" ]; then
  say error "resources/runtime is incomplete. Extract the whole download again."
  exit 1
fi

# A system too old for this build, or one missing a library, gets a plain message instead of
# the loader's. The build needs glibc 2.38 and libstdc++ from GCC 13 or newer.
if command -v ldd >/dev/null 2>&1; then
  missing="$(cd "$RUNTIME" && ldd "$GAME" "$SETUP" librexgpu-xenos.so 2>&1 | sed -E -n \
    -e 's/^.*: ([^ :]+): version .([A-Z]+_[0-9.]+). not found.*/\1 (\2)/p' \
    -e 's/^[[:space:]]*([^ ]+) => not found.*/\1/p' | sed 's#^/.*/##' | sort -u | head -6)"
  if [ -n "$missing" ]; then
    hint="Install the missing libraries with your system's package manager."
    case "$missing" in *GLIBC*|*CXXABI*)
      hint="This build needs glibc 2.38 and libstdc++ (GCC) 13 or newer, as on SteamOS, Ubuntu 24.04, Fedora 39, Debian 13, Arch or later. On an older system, the Windows version runs under Proton." ;;
    esac
    say error "Aegis Wing cannot start on this system. Missing:${NL}${missing}${NL}${NL}${hint}"
    exit 1
  fi
fi

# RecompLauncher's setup step: import once (resources/runtime/aegis_wing_setup --prepare
# prints its progress and, last, why it failed), never start the game.
if [ "$PREPARE" = 1 ]; then
  exec "$SETUP" --prepare ${package:+"$package"}
fi

if [ "$setup" = 1 ] || ! "$SETUP" --check; then
  if [ -n "$package" ]; then
    run_setup "$package" || exit 1
  elif "$SETUP" --find >/dev/null 2>&1; then
    run_setup || exit 1  # a package (or game files) in the Aegis Wing folder
  else
    say msgbox "Select your Xbox 360 Aegis Wing package.${NL}${NL}It is the file named 22A577908CBB... in 5841083C/000D0000 on the console's drive. You can also put it in this Aegis Wing folder; it is found there automatically.${NL}${NL}Your package is only read, never changed."
    package="$(pick_package)"
    if [ -z "$package" ]; then
      say error "No package selected. Start Aegis Wing again to choose one, or run:${NL}\"$HERE/Aegis Wing.sh\" --package <your package>"
      exit 3
    fi
    run_setup "$package" || exit 1
  fi
fi

# On a Wayland desktop (KDE Plasma, GNOME...) draw through Wayland directly: through X11 there
# (Xwayland) the picture can freeze every few seconds while the game itself runs evenly (seen
# with the Perfect Dark port on a Steam Deck in desktop mode). Steam's Game Mode (gamescope)
# stays on X11. --video_driver=x11 (or wayland) on the command line wins over both.
if [ -z "${SDL_VIDEO_DRIVER:-}" ] && [ -n "${WAYLAND_DISPLAY:-}" ] &&
   [ -z "${GAMESCOPE_WAYLAND_DISPLAY:-}" ] && [ "${XDG_CURRENT_DESKTOP:-}" != gamescope ]; then
  export SDL_VIDEO_DRIVER=wayland,x11
fi

cd "$RUNTIME" || exit 1
exec "$GAME" ${args[@]+"${args[@]}"}
