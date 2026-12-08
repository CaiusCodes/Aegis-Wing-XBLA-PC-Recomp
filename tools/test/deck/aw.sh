#!/bin/bash
# Aegis Wing Linux test rig on the Deck (copied to ~/aw-test by rebuild.sh). The game runs as
# the user unit aw-run (it survives SSH) from the test copy ~/aw-test/app/Aegis Wing, on the
# Deck's desktop.
#   aw.sh fresh [package]    a new test copy from the newest release tarball, imported with
#                            its own aegis_wing_setup (default package: ~/aw-test/pkg/*)
#   aw.sh start [game args]  start through "Aegis Wing.sh" (windowed unless AW_FULLSCREEN=true);
#                            AW_SCRIPT="12,A,..." plays aw_test_script steps
#   aw.sh shots [tag]        the game's Shot:<name> pictures -> ~/aw-test/shots/<tag>-<name>.png
#   aw.sh stop | status | log [regex] [lines]
# AW_APP picks another copy, AW_UNIT another unit (a second copy beside the first), AW_SDL_VIDEO
# sets SDL_VIDEO_DRIVER, AW_NO_WAYLAND=1 leaves WAYLAND_DISPLAY out (X11 through Xwayland).
export XDG_RUNTIME_DIR=/run/user/1000 DBUS_SESSION_BUS_ADDRESS=unix:path=/run/user/1000/bus
APP="${AW_APP:-$HOME/aw-test/app/Aegis Wing}"
UNIT="${AW_UNIT:-aw-run}"
R="$APP/resources/runtime"
mkdir -p ~/aw-test/shots
case "${1:-}" in
  fresh)
    tarball="$(ls -t ~/aw-build-home/aegis-wing/out/release/Aegis-Wing-XBLA-Recomp-v*-linux-x86_64.tar.gz 2>/dev/null | head -1)"
    [ -n "$tarball" ] || { echo "no release tarball: run rebuild.sh"; exit 1; }
    pkg="${2:-$(ls ~/aw-test/pkg/* 2>/dev/null | head -1)}"
    rm -rf "$(dirname "$APP")"; mkdir -p "$(dirname "$APP")"
    tar -xzf "$tarball" -C "$(dirname "$APP")" || exit 1
    echo "copy: $tarball"
    if [ -n "$pkg" ]; then "$R/aegis_wing_setup" "$pkg"; echo "setup exit $?"; fi ;;
  start)
    shift
    systemctl --user stop "$UNIT" 2>/dev/null; systemctl --user reset-failed "$UNIT" 2>/dev/null
    envs=(--setenv=DISPLAY="${AW_DISPLAY:-:0}" --setenv=XDG_CURRENT_DESKTOP="${AW_DESKTOP:-KDE}")
    [ -z "${AW_NO_WAYLAND:-}" ] && envs+=(--setenv=WAYLAND_DISPLAY="${AW_WAYLAND:-wayland-0}")
    [ -n "${AW_SDL_VIDEO:-}" ] && envs+=(--setenv=SDL_VIDEO_DRIVER="$AW_SDL_VIDEO")
    [ -n "${AW_SHADER_CACHE:-}" ] && envs+=(--setenv=MESA_SHADER_CACHE_DIR="$AW_SHADER_CACHE")
    args=(--fullscreen="${AW_FULLSCREEN:-false}")
    [ -n "${AW_SCRIPT:-}" ] && args+=(--aw_test_script="$AW_SCRIPT")
    systemd-run --user --unit="$UNIT" -q "${envs[@]}" "$APP/Aegis Wing.sh" "${args[@]}" "$@"
    echo started ;;
  shots)
    # The game's own pictures from the script's Shot:<name> steps (desktop capture is not
    # allowed over SSH), into ~/aw-test/shots/<tag>-<name>.png.
    tag="${2:-run}"; n=0
    for f in "$APP/resources/userdata/screenshots/"*.png; do
      [ -f "$f" ] || continue
      cp "$f" ~/aw-test/shots/"$tag-$(basename "$f")"; n=$((n + 1))
    done
    echo "$n shots -> ~/aw-test/shots/$tag-*.png" ;;
  stop)
    systemctl --user kill -s KILL "$UNIT" 2>/dev/null; sleep 1
    [ "$UNIT" = aw-run ] && pkill -9 -f "aw-test/app/Aegis Wing/resources/runtime/Aegis Wing" 2>/dev/null
    systemctl --user stop "$UNIT" 2>/dev/null; systemctl --user reset-failed "$UNIT" 2>/dev/null; true ;;
  status) systemctl --user is-active "$UNIT"; pgrep -af "runtime/Aegis Wing" | head -3 ;;
  log)
    f="$(ls -t "$R/logs/"*.log 2>/dev/null | grep -v setup.log | head -1)"
    echo "== $f"
    grep -a -E "${2:-error|crash|warn|Vulkan|\[test-script\]|\[system\]|\[netplay\]}" "$f" | cut -c1-220 | tail -"${3:-25}" ;;
  *) sed -n '2,13p' "$0" ;;
esac
