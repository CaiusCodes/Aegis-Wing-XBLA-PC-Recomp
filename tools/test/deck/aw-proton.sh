#!/bin/bash
# The Windows release under Proton without Steam (own prefix ~/aw-test/proton-prefix), on the Deck:
#   aw-proton.sh setup          fresh copy from ~/aw-test/win-staging.tgz (a Windows release folder
#                               "Aegis Wing/"), unattended import through the launcher from
#                               ~/aw-test/pkg/*
#   aw-proton.sh start [args]   the game itself (unit aw-wine), windowed
#   aw-proton.sh stop
# AW_PROTON picks the Proton folder (default "Proton 10.0").
export XDG_RUNTIME_DIR=/run/user/1000 DBUS_SESSION_BUS_ADDRESS=unix:path=/run/user/1000/bus
W=~/aw-test/win
PFX=~/aw-test/proton-prefix
P="$HOME/.local/share/Steam/steamapps/common/${AW_PROTON:-Proton 10.0}/proton"
ENVS=(STEAM_COMPAT_DATA_PATH="$PFX" STEAM_COMPAT_CLIENT_INSTALL_PATH="$HOME/.local/share/Steam" DISPLAY="${AW_DISPLAY:-:0}")
case "${1:-}" in
  setup)
    rm -rf "$W"; mkdir -p "$W" "$PFX"; tar -xzf ~/aw-test/win-staging.tgz -C "$W" || exit 1
    pkg="$(ls ~/aw-test/pkg/* | head -1)"
    env "${ENVS[@]}" "$P" run "$W/Aegis Wing/Aegis Wing.exe" --setup --unattended --package "Z:${pkg//\//\\}"
    echo "setup exit $?"
    ls "$W/Aegis Wing/resources"; tail -4 "$W/Aegis Wing/resources/runtime/logs/setup.log" ;;
  start)
    shift
    systemctl --user stop aw-wine 2>/dev/null; systemctl --user reset-failed aw-wine 2>/dev/null
    args=(--fullscreen=false --vblank_timing_log=true)
    [ -n "${AW_SCRIPT:-}" ] && args+=(--aw_test_script="$AW_SCRIPT")
    systemd-run --user --unit=aw-wine -q --setenv=STEAM_COMPAT_DATA_PATH="$PFX" \
      --setenv=STEAM_COMPAT_CLIENT_INSTALL_PATH="$HOME/.local/share/Steam" --setenv=DISPLAY="${AW_DISPLAY:-:0}" \
      "$P" run "$W/Aegis Wing/resources/runtime/Aegis Wing.exe" "${args[@]}" "$@"
    echo started ;;
  stop)
    # wineserver -k first: it ends the prefix's processes and removes its /dev/shm/wine-*-fsync file
    WINEPREFIX="$PFX/pfx" "$(dirname "$P")/files/bin/wineserver" -k 2>/dev/null; sleep 2
    systemctl --user kill -s KILL aw-wine 2>/dev/null; sleep 1
    pkill -9 -f 'runtime/Aegis Wing.exe' 2>/dev/null; pkill -9 -f 'runtime\\Aegis Wing.exe' 2>/dev/null
    WINEPREFIX="$PFX/pfx" "$(dirname "$P")/files/bin/wineserver" -k 2>/dev/null
    ino=$(stat -c '%i' "$PFX/pfx" 2>/dev/null) && rm -f "/dev/shm/wine-$(printf '%x' "$ino")-fsync"
    systemctl --user reset-failed aw-wine 2>/dev/null; true ;;
  *) sed -n '2,8p' "$0" ;;
esac
