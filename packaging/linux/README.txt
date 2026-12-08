AEGIS WING XBLA RECOMP (LINUX)
==============================
Version @VERSION@

This is a portable native Linux recompilation of the Xbox 360 release of
Aegis Wing, built with ReXGlue. It runs without Wine or Proton, on desktop
Linux and on the Steam Deck.

IMPORTANT
---------

This release does not contain the original game files. You must supply your
own legally obtained Xbox 360 Aegis Wing package (the Xbox LIVE Arcade game
file).

Supported title:
  Aegis Wing
  Xbox 360 Title ID: 5841083C

Requirements:
  64-bit x86 Linux with a Vulkan graphics driver (Mesa's RADV or ANV, or
  NVIDIA's driver), and an X11 or Wayland desktop. Steam Deck: SteamOS 3.
  glibc 2.38 and libstdc++ (GCC) 13 or newer: SteamOS, Ubuntu 24.04,
  Linux Mint 22, Fedora 39, Debian 13, Arch, or later. Older systems
  (Ubuntu 22.04, Debian 12) can run the Windows version under Proton.
  Optional: zenity or kdialog for the setup windows (SteamOS and most
  desktops have one); without them setup runs in the terminal.

FIRST-TIME SETUP
----------------

1. Extract the release to a writable folder, for example:
     tar -xzf Aegis-Wing-XBLA-Recomp-v@VERSION@-linux-x86_64.tar.gz
   You get one folder, "Aegis Wing".
   Tip: put your package file in that folder, or in a folder called
   "Game Package" inside it, and it is found automatically.
2. Run "Aegis Wing.sh" (double-click it, or ./"Aegis Wing.sh" in a
   terminal).
3. If your package was not found, you are asked to select it. Game files
   already extracted from the package (a folder holding default.xex and
   Media) work too: pass the folder with --package (see below).
4. The package is checked, its game data is imported, and the game starts.

From then on, "Aegis Wing.sh" starts the game straight away. Setup only reads
your package; it never changes, moves or deletes it, and it is not needed
again. Nothing is installed outside this folder and no administrator rights
are needed. Setup does not download anything and the game does not contact
Xbox LIVE. The game goes online only for LAN games and when you choose Check
for Updates (Help & Options, Settings), which asks GitHub for the newest
version number; if one is newer, choosing it again opens the download page in
your browser.

From a terminal:
  ./"Aegis Wing.sh" --package <package or folder>   import from it if needed
  ./"Aegis Wing.sh" --setup [package or folder]     import again
Other arguments are passed to the game, for example --fullscreen=true.

STEAM DECK
----------

In Desktop Mode, extract the release, run "Aegis Wing.sh" once to import
your package, then add "Aegis Wing.sh" to Steam (Steam, Games, Add a
Non-Steam Game to My Library, Browse). Do not choose a Proton version for
it. It then starts from Game Mode like any other game; the Deck's controls
work as an Xbox controller.

CONTROLS
--------

An Xbox controller (or the Steam Deck's controls) works as on the console.
Keyboard and mouse are always on as well:

  Arrow keys        Fly / move through menus (D-pad)
  Space             A (fire, confirm)
  Shift             B (back)
  Escape            Back in menus, pause during play
  Enter             Start
  X, Y              X and Y buttons
  Mouse             Point at menu items; left click is A, right click is B

Without a controller connected, the title screen says "Press Any Key": any
key or mouse click continues, and the button prompts in the menus and the
co-op prompt over the ships show your keys instead of the controller's
buttons. The game picks its prompts when it starts, so restart it after
plugging a controller in or out, or after changing keys. The Settings and
High Scores screens switch at once.

To change the keys, open Help & Options, Settings, Keyboard Controls. Pick
an action, press Enter (or click it), then press the new key or mouse
button; Esc cancels. Each key does one thing: a key you move is taken off
the action it was on. Reset to Defaults puts every key back.

PLAYER NAME AND LAN GAMES
-------------------------

You get a random player name, shown in the lobby, during play and in LAN
games. To change it, open Help & Options, Settings and choose Player Name:
Left and Right (or A) pick another name from the list, and Enter or a mouse
click lets you type your own (up to 15 characters).

Join LAN Game and Create LAN Game, under Multiplayer, play over your local
network or a virtual LAN (ZeroTier, Tailscale, Radmin VPN, Hamachi and the
like), also with players on the Windows release of the same version. Single
player and local multiplayer never use the network.

If you run a firewall, allow UDP ports 3076 (finding games) and 21000 (the
game itself) on your local network. Everyone needs the same version: a game
created by an older version is listed as such and cannot be joined.

GRAPHICS AND PERFORMANCE
------------------------

The defaults are light. Help & Options, Settings, Display has (with Display
Mode, Resolution and Show FPS):
  Render Scale    1x (1280x720, the default), 2x (2560x1440) or 3x
                  (3840x2160). Higher is sharper but needs a faster graphics
                  card. Leaving Settings restarts the game to apply it (from
                  the pause menu it applies the next time the game starts).
  Upscaling       Off (the original look), Sharpen (AMD CAS) or FSR
                  (AMD FSR 1). Applies at once.
  Anti-Aliasing   Off, FXAA or FXAA Extreme: smooths jagged edges. Applies
                  at once.
  VSync           On (the default) prevents tearing. On a FreeSync or
                  G-Sync screen choose G-Sync / FreeSync for the smoothest
                  60 FPS. Off can tear.

On the Steam Deck the 1x default matches its screen. The game draws with
Vulkan. The first minute can stutter while it prepares its shaders; the
graphics driver keeps them for the next time.

"Aegis Wing.sh" lets the game draw through Wayland directly on a Wayland
desktop (KDE Plasma, GNOME), and through X11 elsewhere and in the Steam
Deck's Game Mode. To choose yourself, pass --video_driver=x11 or
--video_driver=wayland.

If the game stutters, set vblank_timing_log = true in
resources/userdata/aegis_wing.toml, play for a minute and include the newest
file from resources/runtime/logs when reporting it.

PORTABLE DATA
-------------

Everything stays inside the extracted "Aegis Wing" folder:

  Aegis Wing.sh               Run this to play (and to set up the first time)
  README.txt, licenses/       This file and the third-party notices
  resources/
    runtime/                  The game, its libraries and aegis_wing_setup
      logs/                   Game and setup logs
    assets/                   Game data imported from your package
    userdata/                 Saves, high scores, caches and aegis_wing.toml
                              (display, audio and control settings)

The folder can be moved or copied anywhere. To back up your progress, copy
resources/userdata. Do not rename the numbered folders inside it.

To keep your saves and settings somewhere else, write that folder's full
path as the only line of resources/userdata-location.txt (copy your current
resources/userdata there first).

UPDATING
--------

To update, extract a new release over this folder: your resources/assets and
resources/userdata are kept. Or extract it into a new folder and run
./"Aegis Wing.sh" --package <the old Aegis Wing folder>: the game data is
copied from the old copy (copy resources/userdata across yourself to keep
your saves).

TROUBLESHOOTING
---------------

If setup rejects your package, the reason is shown and written to
resources/runtime/logs/setup.log. If the game does not start, run
./"Aegis Wing.sh" in a terminal to see why. When reporting a problem,
include the newest files from resources/runtime/logs (and
resources/runtime/crash_backtrace.txt after a crash). Logs show your home
folder as "~".

LEGAL
-----

Aegis Wing, Xbox, Xbox 360 and related names and marks belong to their
respective owners. This is an unofficial fan project, not affiliated with or
endorsed by them. Third-party notices and license texts are in the licenses
folder.

After setup, resources/assets contains data from your own package. Do not
share the folder once you have played from it; share the release download
instead.

resources/runtime/aegis_wing_setup (the setup tool) includes a package reader
derived from Velocity and is licensed under the GNU GPL version 3
(licenses/LICENSE-Extract-STFS.txt); its source is in the project repository.
The game in resources/runtime is a separate program under the BSD 3-Clause
licence of this project and ReXGlue (licenses folder).
