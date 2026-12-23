<p align="center">
  <img alt="Bait & Tackle" src="branding/bait-and-tackle/icon-256.png" width="200">
</p>

<h1 align="center">Bait &amp; Tackle</h1>

<h3 align="center">A free, open-source game engine compatible with Worms Armageddon, based on WORMHEAD.</h3>

> **This is a fork.** Bait & Tackle is [WORMHEAD](https://github.com/wormhead-dev/wormhead)
> with releases for Windows, macOS and Linux and an updater of its own, played under a
> name of its own, as WORMHEAD's [TRADEMARK.md](TRADEMARK.md) asks of forks. It is not
> made or endorsed by the WORMHEAD project, nor by Team17. You need your own copy of
> Worms Armageddon 3.8.1. [Download and play](#download-and-play) is Bait & Tackle's;
> the page below the line is WORMHEAD's own README, which describes WORMHEAD: its
> Windows-only builds, and its limits on computer teams and missions, are not Bait &
> Tackle's.

## What it adds

Worms Armageddon plays in it as it always has, online with players on Worms Armageddon
too. On top of that, all of it optional:

* **Weapons from the other Worms games.** 52 more, made again for this engine after the
  ones in Worms 2, Open Warfare 2, Reloaded, Revolution, Clan Wars and W.M.D. **Match setup >
  Weapons** turns on one game's set, several, or all of them.
* **Vehicles and mounted guns** after W.M.D's: a tank, a mech, a helicopter, a drillboat
  and a rocket car, and five guns to climb behind. **Match setup > Map** says how many
  there are.
* **Crafting.** Break weapons down for parts, and make others from them, 20 of them made
  no other way.
* **Up to 10 teams of 8 worms**, offline or online, with more than one team on each
  computer.
* **A computer opponent** that moves, takes cover and tries to knock you into the sea, at
  four levels and with five personalities.
* **Single player.** All of Worms Armageddon's training and missions, and Deathmatch.
* **A map editor** that makes landscapes to your settings and sizes them for the teams
  that will play.

Everyone in an online game that uses these needs Bait & Tackle, of the same version.

## Download and play

Download the file for your system from the [latest release](../../releases/latest):

* **Windows** (64-bit or 32-bit): run `BaitAndTackle-Setup.exe`. It is not signed, so
  Windows may say "Windows protected your PC": click **More info**, then **Run anyway**.
  It installs for you alone or for everyone on the computer, and puts Bait & Tackle in
  the Start menu.
* **Mac** (Apple Silicon or Intel, macOS 15 Sequoia or later): open
  `BaitAndTackle-macOS.dmg` and drag Bait & Tackle into Applications. The first time,
  open it from Applications: macOS says it can't check it, because Apple has not
  notarised it. Click **Done**, open **System Settings > Privacy & Security**, click
  **Open Anyway** beside the message about Bait & Tackle, and confirm. From then on it
  opens normally. To get the game's files on a Mac, see [On a Mac](#on-a-mac).
* **Linux**: `BaitAndTackle-x86_64.AppImage` (`BaitAndTackle-i686.AppImage` on 32-bit).
  Make it executable once (in its **Properties**, or `chmod +x BaitAndTackle-x86_64.AppImage`),
  then start it.

The `.zip` and `.tar.gz` files in the release hold the same programs unpacked, for
anyone who prefers them.

**Finding your Worms Armageddon.** The first time Bait & Tackle starts, it looks for
the game in every Steam library (Steam's Flatpak and Snap versions too, on Linux),
and on a Mac also in CrossOver and Whisky bottles and where Steam's console downloads
it (see below). If it finds none, it asks you to choose the folder that holds `WA.exe`
and the `DATA` folder. The folder must be writable, because your teams, schemes and
replays are saved there.

**Updates.** Bait & Tackle looks for a new version shortly after it starts and every
six hours while it runs. When there is one, a window over the menu says so, never over a
match: **Update now** downloads it while you play on, and once it is ready, **Restart
now** installs it at once, or **When I quit** installs it as you leave. A copy that can't
install updates itself, such as one unpacked from a `.zip`, gets a button to the download
page. **Settings > General** has the same buttons. Turn on **Install updates
automatically** there to have new versions downloaded by themselves, or turn off **Look
for updates** to stop looking.

**Something went wrong?** Tell us, whether it crashed or just didn't look right. In
**Settings > General > Report a problem**, press **Make**: it puts a zip file with Bait &
Tackle's logs, and its crash file if it crashed, on your Desktop. Then press **Open**
under it, which opens a form on GitHub (you need a free account there). Say what
happened, drag the zip into the form, and send it. Nothing is sent until you do, and
everyone can read what you send: the logs show folder names, which can include the name
you sign in to your computer with. If Bait & Tackle doesn't start at all, use the form
for that on the [issues page](../../issues/new/choose).

### On a Mac

Bait & Tackle runs natively on macOS (Metal graphics, Core Audio sound). You do **not**
need Wine, CrossOver or Steam Play: only the game's *files* come from Steam. Checked on
an M4 MacBook Pro.

**Getting the Worms Armageddon files.** Steam for Mac lists Worms Armageddon as
Windows-only and won't install it, but an account that owns it can download its files
through Steam's console:

1. With Steam running, open its console: in Terminal, run `open "steam://open/console"`
   (or open that link in a browser). Steam shows a **Console** tab. If it doesn't
   appear, run the command again.
2. Type `download_depot 217200 217201` and press Return. (217200 is the game; 217201
   its one depot, the Windows files of version 3.8.1: about 540 MB unpacked.) Steam
   answers `Depot download complete`.
3. The files are in `~/Library/Application Support/Steam/Steam.AppBundle/Steam/Contents/MacOS/steamapps/content/app_217200/depot_217201/`.
   Bait & Tackle finds them there by itself. Steam may clear that folder later,
   though, so it is better to copy them somewhere permanent:

   ```bash
   mkdir -p ~/Games
   ditto ~/Library/Application\ Support/Steam/Steam.AppBundle/Steam/Contents/MacOS/steamapps/content/app_217200/depot_217201 ~/Games/"Worms Armageddon"
   ```

   Then, when Bait & Tackle asks for the game's folder, choose `~/Games/Worms Armageddon`
   (in the folder chooser, Shift-Command-G lets you type the path). The same console
   command works on Linux and Windows, to get the files without installing the game.

**Running it from Terminal:** `/Applications/Bait\ \&\ Tackle.app/Contents/MacOS/bait-and-tackle --game-dir "$HOME/Games/Worms Armageddon"`.

---

<p align="center">
  <a href="../../releases">Download</a> ·
  <a href="docs/building.md">Build</a> ·
  <a href="CONTRIBUTING.md">Contribute</a> ·
  <a href="docs/roadmap.md">Roadmap</a>
</p>

<p align="center">
  <a href="../../actions/workflows/ci.yml"><img alt="CI" src="https://github.com/wormhead-dev/wormhead/actions/workflows/ci.yml/badge.svg?branch=main"></a>
  <a href="../../actions/workflows/nightly.yml"><img alt="Nightly" src="https://github.com/wormhead-dev/wormhead/actions/workflows/nightly.yml/badge.svg?branch=main"></a>
  <a href="docs/testing.md#coverage"><img alt="Engine coverage" src="https://img.shields.io/endpoint?url=https%3A%2F%2Fraw.githubusercontent.com%2Fwormhead-dev%2Fwormhead%2Fbadges%2Fengine-coverage.json"></a>
  <a href="docs/testing.md#coverage"><img alt="App coverage" src="https://img.shields.io/endpoint?url=https%3A%2F%2Fraw.githubusercontent.com%2Fwormhead-dev%2Fwormhead%2Fbadges%2Fapp-coverage.json"></a>
</p>

---

WORMHEAD is an independent, open-source game engine compatible with
**Worms Armageddon 3.8.1**. It runs on your own copy of the game and ships
none of Team17's files.

- **Compatible with 3.8.1.** Same physics, same rules, same results, so replays and online matches stay in step.
- **Online with everyone.** WormNET, WormNAT2 and LAN, with players on WA or WORMHEAD.
- **Modern UI.** Mouse, keyboard or gamepad, every button rebindable.
- **Modern renderer.** Vulkan or Direct3D 12, with zoom and shadows.
- **Open source.** GPL-3.0: read it, change it, share it.

## Play

You need your own copy of Worms Armageddon, updated to 3.8.1. Grab a Windows
build from [Releases](../../releases), unpack it and run `wormhead.exe`. It
finds a Steam copy by itself; for a GOG or CD copy, pick its folder. The
folder must be writable, since your teams, schemes and replays are saved
there.

## Limitations

- **Computer teams.** AI logic is not implemented. Replays with computer teams won't play.
- **Missions and training.** No campaign, training or deathmatch, and no replays of them.
- **Other languages.** English only, for now.
- **Very old replays.** Replays from before WA 3.6.22 (2004) don't play.
- **Windows builds only for now.** On Linux, build it from source. There's no Mac version.

## Testing

- **Coverage measured every night.** The badges show how much of the engine and the app the tests run on GitHub. GitHub has no copy of the game, so the tests that need one are left out there.
- **Fuzzed every night.** Everything that reads outside bytes, from replays and maps to schemes and network messages, has a fuzz target. Each night starts from what the nights before found.
- **Sanitizers every night.** The tests run under AddressSanitizer and UndefinedBehaviorSanitizer.
- **Strict builds.** Warnings are errors on MSVC, GCC and Clang, and clang-tidy and clang-format are enforced.
- **Checked for compatibility.** Replays recorded by Worms Armageddon play through with the same checksum at every sync point.

More in [docs/testing.md](docs/testing.md).

## Build

You need CMake 3.28 or newer, Ninja, Git and a C++23 compiler: Visual Studio
2026 on Windows, GCC 16 or Clang 23 on Linux. The first configure downloads
the libraries WORMHEAD uses, so it needs the internet.

### Windows

Open the "x64 Native Tools Command Prompt for VS 2026" and run:

```
cmake --preset msvc
cmake --build --preset msvc-release --target wormhead
```

The game is `build\msvc-x64\code\app\core\Release\wormhead.exe`. The x86
prompt makes a 32-bit build in `build\msvc-x86` instead.

### Linux

SDL builds only the window and sound parts it finds the development
packages for, so install them before the first configure. On Debian and
Ubuntu:

```
sudo apt install pkg-config libx11-dev libxext-dev libxrandr-dev libxcursor-dev \
    libxfixes-dev libxi-dev libxss-dev libxtst-dev libxkbcommon-dev libwayland-dev \
    libegl-dev libdecor-0-dev libasound2-dev libpulse-dev libpipewire-0.3-dev \
    libudev-dev libdbus-1-dev
```

Then:

```
export CC=gcc CXX=g++
cmake --preset linux
cmake --build --preset linux-release --target wormhead
```

The game is `build/linux/code/app/core/Release/wormhead`. If you install a
package later, configure a fresh build folder: SDL keeps what it found the
first time. To build with Clang and libc++, see
[docs/building.md](docs/building.md).

### More

`--target wormhead` builds just the game. Leave it out to build the tests
too. Running the tests, the Visual Studio solution, other distributions and
the build options are in [docs/building.md](docs/building.md).

## Licence

GPL-3.0-or-later ([LICENSE](LICENSE), [NOTICE.md](NOTICE.md),
[TRADEMARK.md](TRADEMARK.md)). A fan project, not affiliated with, endorsed
by or sponsored by Team17. Worms and Worms Armageddon are trademarks of Team17
Digital Limited, named here only to say which game WORMHEAD is compatible
with.
