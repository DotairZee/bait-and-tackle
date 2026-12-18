# SPDX-License-Identifier: GPL-3.0-or-later
"""Packs a built Bait & Tackle into a release archive (.github/workflows/release.yml,
.github/workflows/bait-and-tackle-release.yml).

The archive holds one folder, named as the archive is:

    bait-and-tackle-<version>-<platform>/
        bait-and-tackle or bait-and-tackle.exe, or the macOS app bundle
            "Bait & Tackle.app" (built as bait-and-tackle.app)
        fonts/ and pages/, as the build copied them beside the executable
            (in the bundle's Contents/Resources on macOS)
        LICENSE, NOTICE.md, TRADEMARK.md
        third-party/, the licence of each library built into the executable

Run it from the repository's root after a Release build of the `wormhead`
target:

    python3 scripts/package_release.py --app-dir build/linux-clang/code/app/core/Release \\
        --deps-dir build/linux-clang/_deps --platform linux-x64 --out dist

A dependency's source is its <name>-src folder in --deps-dir or, when CPM
fetched it into its source cache (CPM_SOURCE_CACHE), the folder the build's
CMakeCache.txt, beside --deps-dir, names for it.

The version in the archive's name is the one the executable was built with,
as `bait-and-tackle --version` prints it. --archive-name names the archive
and its folder instead (without the extension), for a release whose files
keep the same names from one version to the next. --tag v1.2.3 also checks
that the tag names that version, and stops before packing anything if it
doesn't. The archive is a .zip for a Windows or macOS platform and a .tar.gz
for the others. On macOS the libraries the app links from outside macOS,
such as Homebrew's libc++, are copied into the bundle's Contents/Frameworks
and the app is pointed at them there. A library built for a newer macOS
than the app raises the bundle's LSMinimumSystemVersion to that one, so the
bundle never claims to run where a library it carries cannot load. The
bundle is signed ad hoc, as Apple Silicon needs every program to be, and the
.zip is made by ditto, which keeps the bundle's links and permissions. It
prints the archive's path.
"""

import argparse
import pathlib
import plistlib
import re
import shutil
import subprocess
import sys
import tarfile
import tempfile
import zipfile

ROOT = pathlib.Path(__file__).resolve().parent.parent

# The repository's own notices.
NOTICES = ("LICENSE", "NOTICE.md", "TRADEMARK.md")

# What the build copies beside the executable (code/app/core/CMakeLists.txt,
# wh_app_files).
APP_FOLDERS = ("art", "fonts", "pages")

# The macOS app bundle, and where in it the executable and the app's folders
# are.
BUNDLE = "bait-and-tackle.app"
BUNDLE_PROGRAM = "Contents/MacOS/bait-and-tackle"
# The name the bundle is packed under, which Finder and the Dock show.
PACKED_BUNDLE = "Bait & Tackle.app"
BUNDLE_RESOURCES = "Contents/Resources"
BUNDLE_FRAMEWORKS = "Contents/Frameworks"
BUNDLE_INFO = "Contents/Info.plist"

# Where macOS keeps its own libraries, which every Mac has.
SYSTEM_LIBRARIES = ("/usr/lib/", "/System/")

# Each library built into the executable: its folder under the dependencies'
# folder (CPM's <name>-src), the licence files in it, and the name each is
# packed as. Catch2 and CPM.cmake are only for building and testing.
LICENCES = (
    ("sdl3-src", "LICENSE.txt", "SDL3-LICENSE.txt"),
    ("sdl3_image-src", "LICENSE.txt", "SDL3_image-LICENSE.txt"),
    ("rmlui-src", "LICENSE.txt", "RmlUi-LICENSE.txt"),
    ("freetype-src", "LICENSE.TXT", "FreeType-LICENSE.txt"),
    ("freetype-src", "docs/FTL.TXT", "FreeType-FTL.txt"),
    ("spdlog-src", "LICENSE", "spdlog-LICENSE.txt"),
    ("tomlplusplus-src", "LICENSE", "tomlplusplus-LICENSE.txt"),
    ("cxxopts-src", "LICENSE", "cxxopts-LICENSE.txt"),
    ("zlib-src", "LICENSE", "zlib-LICENSE.txt"),
    # Parts of those libraries under licences of their own, built in too.
    ("sdl3-src", "src/video/yuv2rgb/LICENSE", "SDL3-yuv2rgb-LICENSE.txt"),
    ("sdl3-src", "src/hidapi/LICENSE.txt", "SDL3-hidapi-LICENSE.txt"),
    ("sdl3-src", "src/hidapi/LICENSE-bsd.txt", "SDL3-hidapi-LICENSE-bsd.txt"),
    ("rmlui-src", "Include/RmlUi/Core/Containers/LICENSE.txt", "RmlUi-containers-LICENSE.txt"),
    ("freetype-src", "src/bdf/README", "FreeType-bdf-README.txt"),
    ("freetype-src", "src/pcf/README", "FreeType-pcf-README.txt"),
)

# SDL_image decodes PNG and the other formats with its copy of stb_image,
# whose licence is the last part of the header itself.
STB_IMAGE = ("sdl3_image-src", "src/stb_image.h", "stb_image-LICENSE.txt")
STB_LICENCE_START = "This software is available under 2 licenses"
STB_LICENCE_END = "-" * 78


def built_version(program: pathlib.Path) -> str:
    """The version `program` was built with, as its --version prints it: "bait-and-tackle 1.2.3 (1a2b3c4d5e6f)"."""
    run = subprocess.run([program, "--version"], capture_output=True, text=True, timeout=60, check=False)
    found = re.fullmatch(r"bait-and-tackle (\d+\.\d+\.\d+)( \(\S+\))?\s*", run.stdout)
    if run.returncode != 0 or not found:
        sys.exit(f"{program} --version printed {run.stdout!r} and returned {run.returncode}")
    return found.group(1)


def stb_licence(header: pathlib.Path) -> str:
    lines = header.read_text(encoding="utf-8", errors="replace").splitlines()
    start = next((i for i, line in enumerate(lines) if line.startswith(STB_LICENCE_START)), None)
    if start is None:
        sys.exit(f"{header} has no licence")
    end = max((i for i, line in enumerate(lines) if line == STB_LICENCE_END), default=start)
    if end <= start:
        sys.exit(f"{header}'s licence has no end after its start")
    return "\n".join(lines[start:end]) + "\n"


def executable(app_dir: pathlib.Path) -> pathlib.Path:
    for name in ("bait-and-tackle.exe", "bait-and-tackle", f"{BUNDLE}/{BUNDLE_PROGRAM}"):
        if (app_dir / name).is_file():
            return app_dir / name
    sys.exit(f"{app_dir} has no bait-and-tackle executable")


def dependency_source(deps_dir: pathlib.Path, source: str) -> pathlib.Path:
    """The folder of the dependency whose CPM folder is `source` (<name>-src).

    CPM fetches into --deps-dir, or into its source cache, and then records
    the folder in the build's cache as CPM_PACKAGE_<Name>_SOURCE_DIR.
    """
    if (deps_dir / source).is_dir():
        return deps_dir / source
    cache = deps_dir.parent / "CMakeCache.txt"
    name = source.removesuffix("-src")
    if cache.is_file():
        for line in cache.read_text(encoding="utf-8", errors="replace").splitlines():
            key, _, value = line.partition("=")
            found = re.fullmatch(r"CPM_PACKAGE_(\w+)_SOURCE_DIR:INTERNAL", key)
            if found and found.group(1).lower() == name and pathlib.Path(value).is_dir():
                return pathlib.Path(value)
    sys.exit(f"no {deps_dir / source}, and {cache} names no folder for {name}")


def fill(folder: pathlib.Path, app_dir: pathlib.Path, deps_dir: pathlib.Path) -> None:
    if (app_dir / BUNDLE).is_dir():
        fill_bundle(folder, app_dir / BUNDLE)
    else:
        program = executable(app_dir)
        shutil.copy2(program, folder / program.name)
        for name in APP_FOLDERS:
            if not (app_dir / name).is_dir():
                sys.exit(f"{app_dir} has no {name}/: build the wormhead target first")
            shutil.copytree(app_dir / name, folder / name)
    for name in NOTICES:
        shutil.copy2(ROOT / name, folder / name)

    third_party = folder / "third-party"
    third_party.mkdir()
    for source, file, packed in LICENCES:
        path = dependency_source(deps_dir, source) / file
        if not path.is_file():
            sys.exit(f"no {path}")
        shutil.copy2(path, third_party / packed)
    source, file, packed = STB_IMAGE
    licence = stb_licence(dependency_source(deps_dir, source) / file)
    (third_party / packed).write_text(licence, encoding="utf-8", newline="\n")


def fill_bundle(folder: pathlib.Path, bundle: pathlib.Path) -> None:
    """Copies the macOS app bundle and signs the copy ad hoc, its fonts and pages sealed in."""
    for name in APP_FOLDERS:
        if not (bundle / BUNDLE_RESOURCES / name).is_dir():
            sys.exit(f"{bundle} has no {name}/: build the wormhead target first")
    shutil.copytree(bundle, folder / PACKED_BUNDLE, symlinks=True)
    take_in_libraries(folder / PACKED_BUNDLE)
    raise_minimum_macos(folder / PACKED_BUNDLE)
    subprocess.run(["codesign", "--force", "--sign", "-", folder / PACKED_BUNDLE], check=True, timeout=300)


def linked_libraries(binary: pathlib.Path) -> list[str]:
    """The install names of the libraries `binary` links, as otool -L lists them, its own id left out."""
    run = subprocess.run(["otool", "-L", binary], capture_output=True, text=True, timeout=60, check=True)
    names = [line.strip().split(" (")[0] for line in run.stdout.splitlines()[1:]]
    own = subprocess.run(["otool", "-D", binary], capture_output=True, text=True, timeout=60, check=True)
    ids = own.stdout.splitlines()[1:]
    return [name for name in names if name not in ids]


def take_in_libraries(bundle: pathlib.Path) -> None:
    """Copies each library the app needs from outside macOS into Contents/Frameworks, and links it there."""
    program = bundle / BUNDLE_PROGRAM
    frameworks = bundle / BUNDLE_FRAMEWORKS
    # Each copy, by its file name, and the folder its original is in, where a
    # library it names by @rpath or @loader_path is found.
    copied: dict[str, pathlib.Path] = {}
    waiting = [(program, program.parent)]
    while waiting:
        binary, origin = waiting.pop()
        for name in linked_libraries(binary):
            if name.startswith(SYSTEM_LIBRARIES):
                continue
            file_name = pathlib.Path(name).name
            source = pathlib.Path(name)
            if name.startswith(("@rpath/", "@loader_path/")):
                source = origin / file_name
            elif name.startswith("@"):
                sys.exit(f"{binary} links {name}, which isn't a path the packer can follow")
            if file_name not in copied:
                if not source.is_file():
                    sys.exit(f"{binary} links {name}, and {source} isn't there")
                frameworks.mkdir(exist_ok=True)
                copy = frameworks / file_name
                shutil.copy2(source.resolve(), copy)
                copy.chmod(0o755)
                subprocess.run(["install_name_tool", "-id", f"@rpath/{file_name}", copy], check=True, timeout=60)
                copied[file_name] = copy
                waiting.append((copy, source.resolve().parent))
            if name != f"@rpath/{file_name}":
                subprocess.run(["install_name_tool", "-change", name, f"@rpath/{file_name}", binary], check=True,
                               timeout=60)
    if copied:
        subprocess.run(["install_name_tool", "-add_rpath", "@executable_path/../Frameworks", program], check=True,
                       timeout=60)
    # Each library is signed on its own before the bundle that seals it in.
    for copy in copied.values():
        subprocess.run(["codesign", "--force", "--sign", "-", copy], check=True, timeout=60)


def minimum_macos(binary: pathlib.Path) -> tuple[int, ...]:
    """The newest macOS any architecture of `binary` was built for: the minos otool -l lists."""
    run = subprocess.run(["otool", "-arch", "all", "-l", binary], capture_output=True, text=True, timeout=60,
                         check=True)
    found: list[tuple[int, ...]] = []
    command = ""
    for line in run.stdout.splitlines():
        words = line.split()
        if len(words) == 2 and words[0] == "cmd":
            command = words[1]
        elif len(words) == 2 and ((command == "LC_BUILD_VERSION" and words[0] == "minos") or
                                  (command == "LC_VERSION_MIN_MACOSX" and words[0] == "version")):
            found.append(tuple(int(number) for number in words[1].split(".")))
    if not found:
        sys.exit(f"otool -l names no minimum macOS for {binary}")
    return max(found)


def raise_minimum_macos(bundle: pathlib.Path) -> None:
    """Raises the bundle's LSMinimumSystemVersion to the newest macOS its program or its libraries were built for."""
    binaries = [bundle / BUNDLE_PROGRAM]
    if (bundle / BUNDLE_FRAMEWORKS).is_dir():
        binaries += sorted((bundle / BUNDLE_FRAMEWORKS).iterdir())
    newest = max(minimum_macos(binary) for binary in binaries)
    info_file = bundle / BUNDLE_INFO
    info = plistlib.loads(info_file.read_bytes())
    stated = tuple(int(number) for number in str(info.get("LSMinimumSystemVersion", "0")).split("."))
    if newest > stated:
        info["LSMinimumSystemVersion"] = ".".join(str(number) for number in newest)
        info_file.write_bytes(plistlib.dumps(info))
        print(f"LSMinimumSystemVersion raised from {'.'.join(map(str, stated))} to "
              f"{info['LSMinimumSystemVersion']}, the newest macOS a library in the bundle was built for",
              file=sys.stderr)


def pack(folder: pathlib.Path, out: pathlib.Path, platform: str) -> pathlib.Path:
    out.mkdir(parents=True, exist_ok=True)
    if platform.startswith("macos"):
        archive = out / f"{folder.name}.zip"
        subprocess.run(["ditto", "-c", "-k", "--keepParent", folder, archive], check=True, timeout=300)
        return archive

    files = sorted(path for path in folder.rglob("*") if path.is_file())
    if platform.startswith("windows"):
        archive = out / f"{folder.name}.zip"
        with zipfile.ZipFile(archive, "w", zipfile.ZIP_DEFLATED) as packed:
            for path in files:
                packed.write(path, path.relative_to(folder.parent).as_posix())
        return archive

    archive = out / f"{folder.name}.tar.gz"
    with tarfile.open(archive, "w:gz") as packed:
        packed.add(folder, arcname=folder.name, filter=owned_by_nobody)
    return archive


def owned_by_nobody(member: tarfile.TarInfo) -> tarfile.TarInfo:
    """The member without the packer's user and group, so every archive is the same whoever packs it."""
    member.uid = 0
    member.gid = 0
    member.uname = ""
    member.gname = ""
    return member


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--app-dir", type=pathlib.Path, required=True, help="the folder the executable is in")
    parser.add_argument("--deps-dir", type=pathlib.Path, required=True,
                        help="CPM's folder of <name>-src folders, in the build folder")
    parser.add_argument("--platform", required=True, help="windows-x64, windows-x86, linux-x64, macos-arm64, ...")
    parser.add_argument("--out", type=pathlib.Path, required=True, help="where the archive goes")
    parser.add_argument("--tag", help="the release's tag, v<version>, checked against the built version")
    parser.add_argument("--archive-name",
                        help="the archive's name without its extension, for bait-and-tackle-<version>-<platform>")
    arguments = parser.parse_args()

    version = built_version(executable(arguments.app_dir))
    if arguments.tag is not None and arguments.tag != f"v{version}":
        sys.exit(f"the tag {arguments.tag} isn't v{version}, the version bait-and-tackle was built with")

    name = arguments.archive_name or f"bait-and-tackle-{version}-{arguments.platform}"
    with tempfile.TemporaryDirectory() as temporary:
        folder = pathlib.Path(temporary) / name
        folder.mkdir()
        fill(folder, arguments.app_dir, arguments.deps_dir)
        print(pack(folder, arguments.out, arguments.platform))


if __name__ == "__main__":
    main()
