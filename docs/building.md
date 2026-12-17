# Building

WORMHEAD builds on Windows, Linux and macOS on Apple Silicon with CMake
presets.

## What you need

- CMake 3.28 or newer, and Ninja. On Linux also pkg-config, through which SDL
  finds most of the system's libraries.
- A C++23 compiler. CI builds with these, and older ones may not work:
  - Visual Studio 2026 (MSVC), for x64 and x86;
  - GCC 16;
  - Clang 23 with libc++;
  - on macOS, Homebrew's LLVM (Clang and its libc++). The libc++ in Xcode's
    SDK lacks parts of C++23 the code uses, such as `std::jthread`.
- Git and a network connection for the first configure: the dependencies
  (Catch2, zlib, SDL3, SDL_image, RmlUi, FreeType, spdlog, toml++, cxxopts) are
  fetched by CPM.cmake at pinned versions. Set the `CPM_SOURCE_CACHE`
  environment variable to a folder to keep them between build folders.
- Python 3, only for the scripts (the library gate, the shader compiler, the
  table generators). The documents under `docs/` write the command as
  `python`. Where that name does not exist, as on many Linux distributions,
  use `python3`, as `CLAUDE.md` does.
- LLVM 23's tools (`clang-format`, `clang-tidy`, `llvm-cov`) for the checks in
  [testing.md](testing.md). A Clang build without ccache also needs
  `clang-scan-deps` ("ccache" below).

You do not need the original game to build, or to run most of the tests. You
need your own copy of Worms Armageddon 3.8.1 to run the app. The repository
holds none of the game's files and must never hold any.

## Presets

Every preset builds into `build/<preset>/`, which is git-ignored. The `msvc`
preset's folder also carries the architecture: `build/msvc-x64` or
`build/msvc-x86`.

| Configure preset | Build presets | Test presets | What it is |
|---|---|---|---|
| `msvc` | `msvc-debug`, `msvc-release` | `msvc-debug`, `msvc-release` | MSVC with Ninja Multi-Config, in the architecture of the developer prompt it runs from. What CI uses |
| `vs-x64`, `vs-x86` | `vs-x64`, `vs-x86` | | A Visual Studio 2026 solution to open in the IDE |
| `linux` | `linux-debug`, `linux-release` | `linux-debug`, `linux-release` | GCC or Clang, whichever `CXX` names |
| `linux-clang` | `linux-clang-debug`, `linux-clang-release` | `linux-clang-debug`, `linux-clang-release` | Clang with libc++ |
| `macos` | `macos-debug`, `macos-release` | `macos-debug`, `macos-release` | Clang from `CXX`, arm64, macOS 14 or newer |
| `coverage`, `linux-coverage` | same name | same name | Clang with llvm-cov coverage |
| `sanitize`, `linux-sanitize` | same name | same name | Clang with AddressSanitizer and UndefinedBehaviorSanitizer |
| `fuzz`, `linux-fuzz` | same name | | Clang, the libFuzzer targets in place of the tests |

The presets without `linux-` in their name (`coverage`, `sanitize`, `fuzz`)
use clang-cl on Windows.

## Windows

From an "x64 Native Tools Command Prompt for VS 2026" (or the x86 one for a
32-bit build):

```
cmake --preset msvc
cmake --build --preset msvc-release
ctest --preset msvc-release --parallel %NUMBER_OF_PROCESSORS%
```

The build folder is `build/msvc-x64` or `build/msvc-x86`, after the prompt's
architecture. Build both before a pull request when you can: x86 has a 32-bit
`size_t`, and MSVC's conversion warnings find things there that x64 does not.

To work in the IDE instead, configure a solution and open the one it writes
in `build/vs-x64`:

```
cmake --preset vs-x64
```

## Linux

```
export CC=gcc CXX=g++          # or clang and clang++
cmake --preset linux           # or linux-clang for Clang with libc++
cmake --build --preset linux-release
ctest --preset linux-release --parallel "$(nproc)"
```

SDL finds what it can use when you configure, and builds only the parts whose
development packages are installed then. Without the X11 or Wayland ones the
app has no window, without ALSA, PulseAudio or PipeWire it has no sound, and
without udev it finds gamepads less reliably. Install them before the first
configure; on Debian and Ubuntu:

```
sudo apt install pkg-config libx11-dev libxext-dev libxrandr-dev libxcursor-dev \
    libxfixes-dev libxi-dev libxss-dev libxtst-dev libxkbcommon-dev libwayland-dev \
    libegl-dev libdecor-0-dev libasound2-dev libpulse-dev libpipewire-0.3-dev \
    libudev-dev libdbus-1-dev
```

SDL's `docs/README-linux.md` lists them for other distributions. It is in
`build/<preset>/_deps/sdl3-src/` after a configure, or under
`CPM_SOURCE_CACHE` when you set it. If you add a package later, configure a
fresh build folder: SDL keeps what it found the first time.

On a machine without a display, such as a container, configure as CI does:

```
cmake --preset linux -DSDL_X11=OFF -DSDL_WAYLAND=OFF -DSDL_UNIX_CONSOLE_BUILD=ON
```

The tests that need a GPU skip when there is none. A software Vulkan driver is
enough to run them: with Mesa's lavapipe installed, set
`VK_ICD_FILENAMES=/usr/share/vulkan/icd.d/lvp_icd.json` and
`SDL_VIDEODRIVER=offscreen`. A few window tests expect a real desktop and fail
on the offscreen driver.

### A build for other machines

A Linux build to hand out needs two things a local one doesn't. First,
libc++ linked in, so a player needs only the system's C library (Ubuntu
24.04's or newer for a build on 24.04; Bait & Tackle's releases are built
on 22.04, "Bait & Tackle's releases" below).
Second, SDL with every backend it can load. Install the packages above,
then, with Clang:

```
cmake --preset linux-clang -DCMAKE_CXX_SCAN_FOR_MODULES=OFF -DCMAKE_EXE_LINKER_FLAGS=-nostdlib++ \
    "-DCMAKE_CXX_STANDARD_LIBRARIES=-Wl,-Bstatic -lc++ -lc++abi -Wl,-Bdynamic"
cmake --build --preset linux-clang-release --target wormhead
```

Before handing it out, check two things.
`build/linux-clang/_deps/sdl3-build/include-config-release/build_config/SDL_build_config.h`
must define `SDL_VIDEO_DRIVER_X11`, `SDL_VIDEO_DRIVER_WAYLAND`,
`SDL_AUDIO_DRIVER_ALSA`, `SDL_AUDIO_DRIVER_PULSEAUDIO`,
`SDL_AUDIO_DRIVER_PIPEWIRE` and `HAVE_LIBUDEV_H` as 1, since SDL leaves out
a backend it didn't find without a word. And `ldd` on
`build/linux-clang/code/app/core/Release/bait-and-tackle` must not list libc++.
`scripts/package_release.py --platform linux-x64` then packs it.

A build to read crash reports with is configured with
`-DWH_RELEASE_SYMBOLS=ON` too. `packaging/linux/split-symbols.sh` then moves
the program's line tables into `bait-and-tackle.debug` beside it, which is
kept and not handed out. The release workflow keeps each system's symbols as
`symbols-<system>` artifacts for 90 days.

## macOS

On a Mac with Apple Silicon, with Xcode's command line tools
(`xcode-select --install`) and [Homebrew](https://brew.sh):

```
brew install cmake ninja llvm
export CC="$(brew --prefix llvm)/bin/clang" CXX="$(brew --prefix llvm)/bin/clang++"
cmake --preset macos -DCMAKE_CXX_SCAN_FOR_MODULES=OFF \
    "-DCMAKE_EXE_LINKER_FLAGS=-L$(brew --prefix llvm)/lib/c++ -L$(brew --prefix llvm)/lib/unwind -lunwind"
cmake --build --preset macos-release
sudo ifconfig lo0 alias 127.0.0.2 up
ctest --preset macos-release --parallel "$(sysctl -n hw.ncpu)"
```

Some tests reach the machine at 127.0.0.2 as well as 127.0.0.1. Linux and
Windows answer every 127.x.x.x address; macOS answers 127.0.0.2 only once
the `ifconfig` line adds it, until the Mac restarts.

The app links Homebrew's libc++, libc++abi and libunwind as shared
libraries; linked in statically, libc++ crashes on macOS. The app is a
bundle, `build/macos/code/app/core/Release/bait-and-tackle.app`, with its
fonts and pages in `Contents/Resources`. The packer names it
`Bait & Tackle.app`. SDL draws with Metal, from the shaders' MSL
code.

To hand it out, pack it with
`scripts/package_release.py --platform macos-arm64`. It copies the libraries
from Homebrew into the bundle's `Contents/Frameworks`, so the app runs on a
Mac without Homebrew, signs the bundle ad hoc and zips it with `ditto`. A
bundle that Apple has not notarised opens the first time only through System
Settings, Privacy & Security, "Open Anyway". `.github/workflows/macos.yml`
builds, tests and packs it on every push.

The original game is for Windows only, so a Mac has it in one of three
ways: Steam for Windows in a CrossOver or Whisky bottle, which the app finds
by itself; Steam for macOS told to fetch the Windows version, also found; or
the game's folder copied from a PC, which the Welcome page asks for.

## Building part of the project

A full build takes a while. To work on one library, build and run only its
tests:

```
cmake --build --preset linux-debug --target wh-sim-tests
ctest --preset linux-debug -R "^wh-sim: "
```

Every test executable is `wh-<library>-tests` (`wh-app-<library>-tests` for the
app), and [testing.md](testing.md) lists the ctest prefixes.

## Options

Pass these with `-D` at configure time.

| Option | Default | What it does |
|---|---|---|
| `WH_APP` | `ON` | Builds the app, its libraries and their tests, and fetches SDL3, SDL_image, RmlUi, spdlog, toml++ and cxxopts. `OFF` builds only the libraries under `code/engine` |
| `WH_RMLUI` | `ON` | Fetches RmlUi and FreeType and builds their tests |
| `WH_CCACHE` | `AUTO` | Compiles through ccache: `AUTO` when it is installed, `ON` to require it, `OFF` never |
| `WH_VERSION` | the newest release tag | The version, MAJOR.MINOR.PATCH ("Versions" below) |
| `WH_WARNINGS_AS_ERRORS` | `ON` | Turn off only to list every warning in one build |
| `WH_RELEASE_SYMBOLS` | `OFF` | Keeps debug symbols in a release build for reading crash reports: line tables on GCC and Clang, a `.pdb` on MSVC. The release workflow turns it on and keeps the symbols as their own artifacts, out of the download |
| `WH_COVERAGE`, `WH_SANITIZE`, `WH_FUZZ` | `OFF` | Set by the presets of those names. They need Clang or clang-cl |
| `WA_GAME_DIR` | from the environment | The installed game's folder, for the tests that read it |
| `WH_RECORDINGS_DIR`, `WH_REPLAYS_DIR` | from the environment | Datasets outside the repository ([testing.md](testing.md)) |
| `WH_DATASETS_REQUIRED` | `OFF` | Makes a test whose dataset is missing fail instead of skip |

## ccache

When ccache is installed, the Ninja presets compile through it and say so at
configure time ("Compiling through ..."). The Visual Studio generator ignores
compiler launchers, so a cached MSVC build uses the `msvc` preset.

With ccache on, the build also embeds MSVC's debug information in the objects
(`/Z7`), turns precompiled headers off and skips the C++ module scan, because
ccache cannot cache a compile that uses any of them.

Without ccache (`WH_CCACHE=OFF`, or `AUTO` where it isn't installed), CMake
runs the module scan, and a Clang build needs `clang-scan-deps` for it: without
it every file fails at its `.ddi` step. Nothing in the project is a module, so
you can also skip the scan with `-DCMAKE_CXX_SCAN_FOR_MODULES=OFF`.

## Running the app

The executable is `bait-and-tackle`, built in `build/<preset>/code/app/core/`
(`build/msvc-x64/...` or `build/msvc-x86/...` for the `msvc` preset). The
`msvc`, `vs-x64`, `vs-x86`, `linux` and `linux-clang` presets build several
configurations, so there it is in a `Debug` or `Release` folder under that.
The command-line
tools are found the same way: `wh-sim-replay` and `wh-input-replay` in
`build/<preset>/code/tools/`, and a library's own tools beside the library:
`wh-assets-dataset` and `wh-assets-land-builder` in
`build/<preset>/code/engine/assets/`, `wh-protocol-wagame-dataset` in
`build/<preset>/code/engine/protocol/`.

The app opens its fonts and pages from `fonts/` and `pages/` beside the
executable. The build copies them there.

```
bait-and-tackle --game-dir "C:\Games\Worms Armageddon"
bait-and-tackle --game-dir <folder> some-match.WAgame
bait-and-tackle --wormnet 192.168.1.20:8080 --wormnat 192.168.1.20
```

`--game-dir` names the game's folder for one run. Without it the app uses the
folder saved in its settings, and on a first run it opens a Welcome page that
asks for one. A `.WAgame` file on the command line plays that replay.

`--wormnet HOST[:PORT]` names the WormNET server the run asks for its rooms
and games, in place of WormNET's own, on port 80 when it names none. The run
takes the chat server from that server's login page, as WA.exe does.
`--wormnat HOST[:PORT]` names the WormNAT2 server for games hosted through it,
in place of `proxy.wormnet.net`, on port 9301 when it names none. The log
says which servers the run asks.

Name a WormNET on your own machine by the machine's network address, not
127.0.0.1. A game hosted directly is listed at the address its host reaches
the server from, and a game at 127.0.0.1 is never listed, as in WA.exe.

The app keeps its settings and its log in the user's folder for
`bait-and-tackle/bait-and-tackle`: `%APPDATA%\bait-and-tackle\bait-and-tackle`
on Windows, `~/Library/Application Support/bait-and-tackle/bait-and-tackle` on
macOS, and `~/.local/share/bait-and-tackle/bait-and-tackle` on Linux (under `$XDG_DATA_HOME` when that is
set).

### After editing a page

The pages (`.rml`, `.rcss`) and the fonts are copied into `pages/` and
`fonts/` beside each executable that loads them, and copied again whenever one
of them changes. A build after a page-only edit brings the new page. Only the
files listed are copied, so a new page goes in its `wh_rmlui_pages` list
(`wh_app_files` in `code/app/core/CMakeLists.txt` for the app's pages).

## Versions

WORMHEAD's version is its greatest release tag, `v<MAJOR.MINOR.PATCH>`. No
file in the repository writes the number down. The configure step reads it
(`cmake/Version.cmake`): from the greatest tag of three plain numbers merged
into the checked-out commit, so `v1.2.0-rc1` and `v01.2.3` don't count. With
no such tag in reach, as in a shallow clone, the version is `0.0.0`. A new tag
configures the project again on the next build.

Configure with `-DWH_VERSION=1.2.3` to set it yourself. It stays in the build
folder: configure with `-DWH_VERSION=` to read the tags again.

A source archive has no `.git` folder. `git archive`, and so the source
archive GitHub offers for each tag, writes the nearest tag into
`cmake/archive-version.txt` (`.gitattributes`), and the configure step reads
it from there and never asks git. An archive of a commit before the first
tag is `0.0.0`.

A build names the version with the commit it was built from, as
`1.2.3 (1a2b3c4d5e6f)`, and adds `-modified` to the commit when the build had
changes not committed. The commit is read on every build, so it never names an
older one. A build outside a git checkout names only the version.

`bait-and-tackle --version` prints it and stops. Each run writes it at the top of
its log, SDL's log names it, and on Windows the executable's Properties show
it.

## Releases

A release is a tag `v<version>` on `main`. To make one:

1. Once CI is green on the commit, tag it and push the tag:
   `git tag v1.2.3 && git push origin v1.2.3`.
2. `.github/workflows/release.yml` checks that the tag is three numbers on
   a commit of `main`, builds two archives with that version, Windows x64 and x86 (MSVC), and
   drafts a GitHub release of the tag with both on it. If a run fails,
   re-run it: it fills the draft a run before it left. There is no Linux
   archive yet: on Linux, build from source ("Linux" above).
3. Check the draft on the repository's Releases page and publish it.

The workflow builds only the app and runs no tests, since CI tested the
commit. It runs only on `wormhead-dev/wormhead`, and only its last job can write
to the repository. Each archive holds
the app, its `fonts/` and `pages/`, `LICENSE`, `NOTICE.md`, `TRADEMARK.md` and
a `third-party/` folder with the licence of every library built into the app.
`scripts/package_release.py` packs one from a local build the same way.

## Bait & Tackle's releases

This fork's releases are made by `.github/workflows/bait-and-tackle-release.yml`,
started by hand from the Actions tab or by the release script after each
versioned push to `main`. Run on any branch it builds everything; only a run
on `main`, while `main` is still the commit it built, publishes. It replaces
the release tagged `nightly`, marked the latest, with these files, whose
names stay the same from one version to the next:

| File | What it is |
|---|---|
| `BaitAndTackle-Setup.exe` | The Windows installer, with the x64 and x86 builds (`packaging/windows/bait-and-tackle.iss`, Inno Setup) |
| `BaitAndTackle-macOS.dmg` | One universal app, Apple Silicon and Intel (`packaging/macos/`) |
| `BaitAndTackle-x86_64.AppImage` | Linux, built on Ubuntu 22.04 (`packaging/linux/make-appimage.sh`) |
| `BaitAndTackle-i686.AppImage` | 32-bit Linux, when its build succeeds |
| `bait-and-tackle-windows-x64.zip`, `-windows-x86.zip`, `-linux-x86_64.tar.gz`, `-linux-i686.tar.gz`, `-macos-universal.zip` | The same programs unpacked (`scripts/package_release.py --archive-name`) |
| `bait-and-tackle-update.txt` | What the game's updater reads: the version, the WORMHEAD version it is based on, the commit, and each installer and AppImage built in that run with its size and SHA-256 |

A file whose build failed is carried over from the previous release, so no
system drops out; the release notes name it, and the updater's list leaves
it out, since it is an older version.

How each is built:

- **Windows**: the `msvc` preset for x64 and x86, as CI builds them, then
  one Inno Setup installer. It installs for the current user unless the
  player chooses all users. The game updates itself by running it with
  `/SILENT /SUPPRESSMSGBOXES /NORESTART /NOCANCEL /CURRENTUSER` (or
  `/ALLUSERS`) and, to be started again afterwards, `/RELAUNCH=1`. Such a run
  waits up to a minute for the game to let go of its `BaitAndTackleRunning`
  mutex, and stops with exit code 1, having changed nothing, if it doesn't.
- **macOS**: both architectures on an Apple Silicon runner with Homebrew's
  LLVM, packed as in "macOS" above. Homebrew has no Intel build of LLVM, so
  x86_64 is cross-compiled, against libc++, libc++abi and libunwind built for
  x86_64 from the same LLVM release's source for macOS 14, and checked under
  Rosetta. The two bundles are joined by `packaging/macos/make-universal.sh`
  (`lipo` on the program and on each library in `Contents/Frameworks`),
  signed ad hoc again and checked by `packaging/macos/check-app.sh`. If one
  architecture fails, the disk image holds the other alone, the notes say
  which Macs it is for, and the updater's list leaves it out. Homebrew
  builds its libraries for the runner's macOS (15), so `package_release.py`
  raises the bundle's `LSMinimumSystemVersion` to the newest macOS any
  library in it needs.
- **Linux**: on Ubuntu 22.04, so the program runs with glibc 2.35 or newer,
  with Clang 23 and libc++ from apt.llvm.org and libc++ linked in, as in "A
  build for other machines" above. `packaging/linux/check-build.sh` checks
  SDL's backends, that libc++ is not loaded and the newest glibc needed. The
  i686 build uses the same Clang with libc++ built for i686 from LLVM's
  source, since apt.llvm.org has no i386 packages, and Ubuntu's i386
  libraries.

Every build compiles only the `wormhead` target and runs no tests: CI and
the macOS workflow test each commit.

### The Mac builds and the MacBook

The macOS workflow and the release's Mac builds run on the owner's MacBook,
a self-hosted runner labelled `zh-mac`, when it is on, and on GitHub's
`macos-15` when it is not. A job called "Choose the Mac" decides, by the
repository variable `ZH_MAC_SEEN`: the MacBook sets it to the time, in Unix
seconds, every 2 minutes while its runner runs, and counts as on while it is
under 5 minutes old. A pull request always gets GitHub's Macs, so code from
a fork never runs on the MacBook. There the tools come installed
(Homebrew's LLVM, CMake, Ninja and ccache), the compiler cache stays on its
disk, nothing runs under sudo, and `caffeinate` keeps it from sleeping
during a job.

The Mac never holds up a release. The release script waits for CI; if the
macOS workflow has not passed on the commit by then, it runs the release
workflow with its `mac` input off, which releases Windows and Linux and
keeps the previous Mac files out of the updater's list, then runs the
release again with the Mac once macOS passes. A macOS run whose tests fail
leaves the Mac out until a later version.

### Collaborators' pushes

What tonsoflaz2 or vendoskeleton push to a branch of this repository is
merged into `main` by itself once CI and macOS have both passed on that
commit (`.github/workflows/collaborator-merge.yml`): a merge commit, after
which CI and macOS run on `main`. A push that conflicts with `main` fails that
workflow and is left for a merge by hand. CI and macOS run on every branch
push for this reason, one run per branch. Nothing here makes a release: that
still takes a version bump and `release.sh`.

## Shaders

`wh-app-gpu`'s shaders are HLSL files in `code/app/gpu/shaders/`.
The build does not compile them: it uses the committed
`code/app/gpu/src/shader_code.cc`. If you change a `.hlsl` file, run

```
python code/app/gpu/shaders/compile_shaders.py
```

with SDL_shadercross installed, and commit the regenerated file in the same
commit. CI fails when the committed code no longer matches the `.hlsl` files.

## The sine table

`code/engine/math/src/sine_table.cc` is written by
`code/engine/math/tools/generate_sine_table.py`, which needs nothing but
Python. Run it again rather than editing the table by hand.
