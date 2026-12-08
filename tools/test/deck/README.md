# Steam Deck rig for the Linux build

The Deck is shared with other projects (GoldenEye, Perfect Dark, Breakdown and others): use it only
when the owner says it is free, and only these names: container `aw-build` (Ubuntu 24.04,
clang-20), its home `~/aw-build-home`, test folder `~/aw-test`, user units `aw-*`.

From Git Bash on the PC:

    ssh -i ~/.ssh/<deck key> deck@<deck address>

`rebuild.sh` takes the address and key from `DECK_IP` and `DECK_KEY`, or from
`tools/test/deck/deck.env` (git-ignored, so neither is ever committed), e.g.

    DECK_IP=192.168.x.y
    DECK_KEY="$HOME/.ssh/<deck key>"

(sshd is not on at boot: the Deck's desktop icon "Keep remote access on".)

| Script | Where | What |
| --- | --- | --- |
| `rebuild.sh` | PC | Packs the project's sources (tracked and new files and `generated/default`; never `game/`, `out/` or the SDK), sends them and these scripts, builds on the Deck as unit `aw-rebuild` and prints the errors and the tarball line. Creates the container first if it is missing. |
| `aw-setup.sh` | Deck | Creates `aw-build` and installs the toolchain and SDL's dev packages (unit `aw-setup`, log `~/aw-build-home/setup.log`). |
| `aw-build.sh` | aw-build | Clones ReXGlue at the pinned commit with its submodules (once), unpacks the sources into `~/aw-build-home/aegis-wing`, configures `linux-amd64-release` (the patch is applied by `cmake/RexgluePatch.cmake` as on Windows), builds, and runs `tools/make_linux_release.sh`. Log `~/aw-build-home/build.log`. |
| `aw.sh` | Deck | The test copy `~/aw-test/app/Aegis Wing`: `fresh` (new copy from the newest tarball, imported from `~/aw-test/pkg/*` by its own `aegis_wing_setup`), `start [args]` (through `Aegis Wing.sh`, unit `aw-run`; `AW_SCRIPT=` plays `aw_test_script`), `shots [tag]` (the PNGs the game saves at `Shot:<name>` script steps, into `~/aw-test/shots`), `stop`, `status`, `log [regex]`. |
| `aw-proton.sh` | Deck | The Windows release under Proton without Steam (own prefix `~/aw-test/proton-prefix`, copy `~/aw-test/win`): `setup` (unpacks `~/aw-test/win-staging.tgz`, a Windows release folder `Aegis Wing/`, and imports `~/aw-test/pkg/*` with the launcher's `--setup --unattended`), `start [args]` (unit `aw-wine`; `AW_SCRIPT=` as above), `stop` (ends the prefix with `wineserver -k`). `AW_PROTON=` picks the Proton folder (default `Proton 10.0`). |

Gotchas (from the Perfect Dark rig): SSH drops now and then, so long work runs as units;
`distrobox enter` swallows a heredoc on stdin (`< /dev/null`); the Bash tool on the PC collapses
`\\` in heredocs, so scripts are written with the Write tool; `*.sh` are LF (`.gitattributes`).
