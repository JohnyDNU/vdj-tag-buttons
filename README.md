# VDJ Tag Buttons

A VirtualDJ 8 plugin that shows a window with one toggle button per tag from
your own list. Pressing a button adds `#tag` to (or removes it from) a field
of every track selected in the browser, keeping everything else in that
field. A button shows whether all, some or none of the selected tracks have
its tag.

![Tag Buttons next to the VirtualDJ browser](assets/screenshot.png)

How to choose, install and use it: [USER_GUIDE.md](USER_GUIDE.md) (it is
also inside every download).

## Variants

| Windows | macOS | Folder in `VirtualDJ/Plugins64` | Opens |
| --- | --- | --- | --- |
| `TagButtons.dll` | `TagButtons.bundle` | `Other` (or `AutoStart`) | with the gear in the effects list |
| `TagButtonsFx.dll` | `TagButtonsFx.bundle` | `SoundEffect` | when the effect is switched on |

The sound-effect variant passes the audio through unchanged; it exists for
setups where general plugins are not available. Install one of them and
restart VirtualDJ. The VirtualDJ folder is `Documents\VirtualDJ` on Windows
and `~/Documents/VirtualDJ` on macOS.

Downloads: the release page of this repository (tagged versions), or the
artifacts of a run of the Build workflow (GitHub requires signing in for
those). The macOS bundles are universal (Apple silicon and Intel) and
signed ad hoc only.

The macOS version is built and its core tests run in CI, but it has not
been tried in VirtualDJ yet.

## Using it

- Select tracks in the browser and press a button. Pressing a button that
  all selected tracks already have removes the tag from all of them;
  otherwise the tag is added where it is missing.
- The plugin uses VirtualDJ's sidelist as scratch space and refuses to work
  while the sidelist holds tracks of your own.
- The button states are read again when the window opens and whenever the
  browsed track changes; the refresh icon in the title bar reads them on
  demand.
- The close button closes the window and switches the plugin off.
- The window follows VirtualDJ's interface language and colour scheme.

Settings (gear):

- `+` adds a button (after the selected one, else at the end); a name that
  is already in the list (case-insensitive) is refused. Up to 64 buttons.
  The reload icon reads `tag-buttons.txt` again.
- Click a button to select it, then move it, put it into a new group or
  delete it.
- "Field": where the tags are kept - Comment (default), User 1 or User 2.
- "Debug log" (off by default): writes `tag-buttons-debug.log`, and the
  last generated window as `tag-buttons-debug-skin.xml` / `.png`, next to
  the plugin.
- The check mark in the title bar goes back to the buttons. Changes are
  saved at once: the list to `tag-buttons.txt`, the field and the log
  switch by VirtualDJ itself, in the plugin's INI file next to it
  (`[autoparams]`: `Switch Debug log 0=...`, `String Tag field 1=...` with
  `comment`, `user1` or `user2`).

For the field to end up in the file tags, turn on `setTagsAuto` in
VirtualDJ's settings.

## Tag list file

`tag-buttons.txt`, next to the plugin. One tag per line; an empty line
separates groups (several empty lines count as one, leading and trailing
ones are dropped, spaces around a line are ignored):

```
hip-hop
R&B
pop

lyrics
instrumental
```

Each line is one tag, whatever characters it holds. In a track field a tag
is written as `#tag` and tags are separated by spaces, so a space inside a
tag is written as `_` (`Peak Time` -> `#Peak_Time`); the rest of the field
is kept. Tags are matched case-insensitively for Latin letters only. A
field value that would contain a backtick, a control character or both
kinds of quotes cannot be passed to VirtualDJ, so such a track is skipped
(the status line says how many).

## Build

CMake 3.20+ and a C++17 compiler. First get the official VirtualDJ 8 SDK
headers into `sdk/` (not committed): the scripts download the SDK archive,
check its SHA-256, copy the three headers and delete everything else. They
do nothing if the headers are already there (`-Force` / `--force`
downloads again).

| Platform | SDK script |
| --- | --- |
| Windows, PowerShell | `./scripts/fetch-sdk.ps1` |
| Windows, cmd | `scripts\fetch-sdk.cmd` |
| macOS, Linux | `sh scripts/fetch-sdk.sh` (needs curl, and unzip or python3) |

Windows (Visual Studio 2022 or Build Tools with the C++ workload):

```powershell
cmake -S . -B build -A x64
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

Output: `build/Release/TagButtons.dll` and `TagButtonsFx.dll`.

macOS (Xcode command line tools), universal binaries:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release "-DCMAKE_OSX_ARCHITECTURES=arm64;x86_64"
cmake --build build
ctest --test-dir build --output-on-failure
```

Output: `build/TagButtons.bundle` and `TagButtonsFx.bundle`.

On Linux only the core library and its tests are built (VirtualDJ has no
Linux version). Without the SDK headers the same holds on every platform.
CTest runs the core tests everywhere, and on Windows also the plugin tests
(the plugin class against a fake VirtualDJ, once per variant).

## Versions and CI

The workflow runs only when a file that goes into the build or the
packages changes (sources, tests, scripts, CMake files, the user
guide, the license, the screenshot, the workflow itself); a change to
`README.md` alone does not start it. Tag pushes always run, and it can be
started by hand (Run workflow).

The version is set in one place, `project(... VERSION x.y.z)` in
`CMakeLists.txt`; VirtualDJ shows it in the plugin info. The Build workflow
(`.github/workflows/build.yml`) runs on every push and pull request: it
builds Windows x64 and macOS universal packages, runs the tests on Windows,
macOS and Linux, and uploads the artifacts:

- `TagButtons-<version>-windows-x64`, `TagButtons-<version>-macos-universal`:
  the plugin files of one platform with `USER_GUIDE.md` and the screenshot;
- `TagButtons-<version>-release`: the release files - `TagButtons-<version>.zip`
  (both platforms, `Windows/` and `macOS/`, the guide and the screenshot),
  `TagButtons.dll`, `TagButtonsFx.dll`, `TagButtons.bundle.zip` and
  `TagButtonsFx.bundle.zip`.

Pushing a tag `v<version>` that matches `CMakeLists.txt` publishes the
release files as a GitHub release.

## Layout

```
src/core/     VirtualDJ-independent logic: tag list, field editing, track
              walk over an abstract host, skin and image generation,
              translations, storage
src/plugin/   VirtualDJ plugin class, debug log, DLL entry point
tests/        core_tests: src/core; plugin_tests: the plugin class with a
              fake VirtualDJ (no framework, run through CTest)
scripts/      SDK download (PowerShell, cmd, POSIX sh)
assets/       screenshot (README, user guide, release packages)
USER_GUIDE.md end-user guide, shipped in every package
.github/      CI: build, test, package, release
```

## License

MIT, see [LICENSE](LICENSE). The VirtualDJ SDK headers are (c) Atomix
Productions; they are downloaded at build time and are not part of this
repository.
