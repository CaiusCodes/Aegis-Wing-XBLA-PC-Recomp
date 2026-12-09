# Aegis Wing XBLA PC Recomp

A native PC port of **Aegis Wing**, the 2007 Xbox Live Arcade co-op shoot-'em-up, for Windows and Linux (including the Steam Deck), built using [ReXGlue](https://github.com/rexglue/rexglue-sdk) static recompilation.

Play at **up to 4K and 60 FPS** with keyboard and mouse or an Xbox controller, four-player local co-op, and LAN / Virtual LAN multiplayer. No emulator required.

**Free and open-source.**

Like the recomp and want to support future projects? You can
tip me on [Ko-fi](https://ko-fi.com/caiuscodes).

[![Support me on Ko-fi](https://ko-fi.com/img/githubbutton_sm.svg)](https://ko-fi.com/caiuscodes)

<a href="https://recomplauncher.com/game/aegis-wing-xbla-pc-recomp"><picture><source media="(prefers-color-scheme: dark)" srcset="https://recomplauncher.com/assets/press/launcher/badge-light.svg"><img alt="Get it on RecompLauncher" src="https://recomplauncher.com/assets/press/launcher/badge-dark.svg" height="48"></picture></a>

![Aegis Wing Main Menu](docs/screenshots/main-menu.jpg)

> **You must provide your own copy of Aegis Wing XBLA.** No original game files or assets are distributed with this project. The launcher imports the required files from your Xbox 360 game package during first-time setup.

## Download & Installation

**[Download the latest release](https://github.com/CaiusCodes/Aegis-Wing-XBLA-PC-Recomp/releases)**, or get it through [RecompLauncher](https://recomplauncher.com/game/aegis-wing-xbla-pc-recomp), which sets the game up from your package and keeps it up to date.

### Windows

1. Download the `-windows-x64.zip` and extract the **Aegis Wing** folder (not into Program Files).
2. Run `Aegis Wing.exe`.
3. Select your Aegis Wing XBLA package using **Browse Package**, or place it alongside the executable for automatic detection. Game files already extracted from the package (a folder with `default.xex` and `Media`) work too.
4. Choose your preferred options: Unlock Stage Select, fullscreen, desktop shortcut and where to keep your saves.
5. Click **Play**.

![Setup window](docs/screenshots/setup.png)

After setup, simply run `Aegis Wing.exe` to play. Your original game package is no longer needed.

**To reopen setup:** run `Aegis Wing.exe --setup` (for example from a shortcut).

### Linux and Steam Deck

1. Download the `-linux-x86_64.tar.gz` and extract it to a writable folder (`tar -xzf <file>`). You get one **Aegis Wing** folder.
2. Run `Aegis Wing.sh`. A package placed in that folder (or in a `Game Package` folder inside it) is found automatically; otherwise you are asked to select it. For game files already extracted from the package, run `./"Aegis Wing.sh" --package <folder>`.
3. Your package is checked, its game data is imported, and the game starts. From then on, `Aegis Wing.sh` starts the game straight away.

**Steam Deck:** in Desktop Mode, run `Aegis Wing.sh` once to import your package, then add `Aegis Wing.sh` to Steam (**Games → Add a Non-Steam Game to My Library**). Don't choose a Proton version for it: it is a native Linux game. The Deck's controls work as an Xbox controller.

The installation is portable, with imported game files, saves and settings stored inside the game folder, or your saves in a folder of your choice.

### System Requirements

- **Windows:** Windows 10 or 11 (64-bit) with a DirectX 12 or Vulkan graphics card
- **Linux:** 64-bit x86 with a Vulkan driver and glibc 2.38 or newer: SteamOS 3 (Steam Deck), Ubuntu 24.04, Linux Mint 22, Fedora 39, Debian 13, Arch or later. Older distributions can run the Windows version under Proton.
- Your own Aegis Wing XBLA package (Title ID `5841083C`, supported build only)

## Features

### Graphics & Performance

- **Native PC Rendering:** DirectX 12 on NVIDIA, Vulkan on other graphics cards and on Linux
- **Up to 4K resolution** with fullscreen and windowed modes
- **60 FPS** gameplay with V-Sync, G-Sync / FreeSync support and an optional FPS counter
- **Render Scale:** 1x, 2x or 3x
- **AMD FSR 1** and **AMD CAS** upscaling and sharpening
- **FXAA** anti-aliasing
- Light on hardware: low CPU and GPU use, with light defaults for older PCs

![Aegis Wing Gameplay](docs/screenshots/gameplay.jpg)

### Controls & Quality of Life

- Full **keyboard and mouse** support with rebindable keys
- On-screen prompts show your **keys** instead of controller buttons when no controller is connected
- **Xbox controller** support
- Native PC settings menus
- Optional Stage Select unlock (normally earned by finishing the game on Insane)
- Local high scores in place of the Xbox LIVE leaderboards
- Built-in update checker
- Portable installation with local saves and settings

![Display settings](docs/screenshots/display-settings.jpg)

### Multiplayer

- **Four-player local co-op** on one PC
- **LAN multiplayer** and online play through Virtual LAN services, with Windows and Linux players in the same game
- Compatible with Radmin VPN, ZeroTier, Tailscale and Hamachi

![Aegis Wing Multiplayer Menu](docs/screenshots/multiplayer-menu.png)

## Keyboard & Mouse Controls

| Key | Action |
|---|---|
| Arrow Keys / W, A, S, D | Fly / Aim |
| Space / Left Click | Fire primary weapon (A) |
| Shift / Right Click | Fire secondary weapon (B) |
| X / R | Attach / Detach (X) |
| Y / E | Y |
| Q, F | Left and right bumpers |
| Esc | Pause / Back in menus |
| Enter | Start |
| Mouse | Point at and click menu items |

Keys can be customised under **Help & Options → Settings → Keyboard Controls**.

Without a controller connected, the menus and the co-op prompt show your keys. The game picks its prompts at start, so restart it after plugging a controller in or out or changing keys.

Xbox controllers use the original console controls.

## Updates

Check for new versions through **Help & Options → Settings → Check for Updates**. It asks GitHub for the newest release only when you choose it, and opens the download page if one is out. Installed through RecompLauncher, the game is updated by RecompLauncher instead, and the game itself never checks.

To update, download the latest release (ZIP or Linux tarball) and extract it over your existing installation. Your imported game files, saves and settings are kept.

Older installations using a separate setup executable and `Game` folder can also be imported during setup.

## Known Limitations

- Linux needs glibc 2.38 or newer (see System Requirements); there is no ARM build.
- Only the supported Aegis Wing XBLA build (Title ID `5841083C`) is accepted.
- Xbox LIVE features are replaced: multiplayer runs over LAN or Virtual LAN, and high scores are kept locally.
- Windows SmartScreen may warn about the unsigned executable (choose **More info → Run anyway**).
- Windows Firewall may request permission for multiplayer connections.

## Reporting Issues

Found a bug? [Open a GitHub Issue](https://github.com/CaiusCodes/Aegis-Wing-XBLA-PC-Recomp/issues) and include your latest log from:

`resources\runtime\logs\` (`resources/runtime/logs/` on Linux)

**For performance or stuttering issues:**

1. Open `resources\userdata\aegis_wing.toml`.
2. Set `vblank_timing_log = true`.
3. Reproduce the issue and close the game.
4. Attach the latest `aegis_wing_NNN.log` to your report.
5. Set it back to `false` afterwards.

Logs never contain your user name: your home folder is written as `%USERPROFILE%` on Windows and `~` on Linux.

## Building from Source

You need Git, CMake, Ninja, Clang and Windows PowerShell, plus your own Aegis Wing package. ReXGlue is the `rexglue-sdk` submodule (upstream v0.9.0); this project's changes to it are in `patches/rexglue.patch`, which CMake applies automatically.

```powershell
git -c core.longpaths=true clone --recurse-submodules --shallow-submodules https://github.com/CaiusCodes/Aegis-Wing-XBLA-PC-Recomp.git
```

Extract your package into `game/`, build the code generator, generate the recompiled code from your own `default.xex`, then build the game:

```powershell
.\tools\Extract-STFS.ps1 -Path <your package> -OutputDir game
cmake --preset win-amd64-release
cmake --build --preset win-amd64-release --target rexglue
.\tools\Regenerate-Code.ps1
cmake --preset win-amd64-release
cmake --build --preset win-amd64-release --parallel
```

The game is built to `out/build/win-amd64-release/Aegis Wing.exe`. `.\tools\Make-Release.ps1` builds the release ZIP (launcher, game, README and licences; never any game data). After editing files in `rexglue-sdk`, save them back to the patch with `.\tools\Save-SdkPatch.ps1`; in a clone without submodules, `.\tools\Get-Sdk.ps1` fetches the SDK.

**Linux:** generate the code as above (the code tools are PowerShell scripts), then build with Clang, lld, CMake, Ninja and patchelf (the releases are built on Ubuntu 24.04 with Clang 20):

```bash
cmake --preset linux-amd64-release -DCMAKE_EXE_LINKER_FLAGS=-fuse-ld=lld -DCMAKE_SHARED_LINKER_FLAGS=-fuse-ld=lld
cmake --build out/build/linux-amd64-release
bash tools/make_linux_release.sh out/build/linux-amd64-release
```

`tools/make_linux_release.sh` builds the release tarball, with the setup tool `aegis_wing_setup` and `Aegis Wing.sh`. `tools/test/deck` has the scripts used to build and test on a Steam Deck.

## Development & Credits

This project builds upon the work of:

- [ReXGlue](https://github.com/rexglue/rexglue-sdk) by Tom Clay and contributors – Static recompilation framework, including code derived from [Xenia](https://xenia.jp).
- [Velocity](https://github.com/hetelek/Velocity) – Xbox 360 package reader used by the launcher.
- [AMD FidelityFX](https://gpuopen.com/fidelityfx-superresolution/) – CAS and FSR 1 upscaling.

The project's own code is released under the [BSD 3-Clause licence](LICENSE). The launcher includes GPL-3.0 components derived from Velocity, and third-party dependencies retain their respective licences. See [packaging/licenses](packaging/licenses) for additional terms.

---

*Aegis Wing and Xbox are trademarks or property of Microsoft. This is an independent fan project and is not affiliated with or endorsed by Microsoft.*
