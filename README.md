# audacity-control-module

An Audacity module that exposes recording control and **live transport state** over a
loopback TCP socket, so an external controller — a Touch Portal plugin, a stream deck,
a script — can start and stop recording *and* show whether Audacity is actually
recording right now.

Target: **Audacity 3.7.8, Windows, x64.** See [PROTOCOL.md](PROTOCOL.md) for the wire
format.

## Why a module and not `mod-script-pipe`

Audacity already ships a scripting interface, and it handles the easy half fine —
`Record1stChoice:` and `Stop:` work over the pipe, because
`MacroCommands::ApplyCommand` dispatches menu commands with `AlwaysEnabledFlag, true`.

Reading status is the problem. `GetInfo` is a `PluginTypeAudacityCommand`, so it goes
through `CommandDispatch::DoAudacityCommand(..., kConfigured, ...)` — which calls
`ProjectAudioManager::Stop()` *before* running the command. **Polling `GetInfo` while
recording stops the recording.** That applies to every `AudacityCommand`, so the pipe
offers no way to ask "are you recording?" at all.

The workaround people reach for — having the external plugin remember what it last
asked for — desyncs the moment the user clicks Record in Audacity's own UI, or the
recording stops by itself.

Inside Audacity the answer is free: `AudioIO` is an
`Observer::Publisher<AudioIOEvent>` that publishes on every transport transition
regardless of cause. This module subscribes to it and pushes the state out. No
polling, no desync.

## Installing

1. Grab `mod-remote-control.dll` from the latest [CI run](../../actions).
2. Drop it into `C:\Program Files\Audacity\modules\` (the folder already exists — it
   is where Audacity's own `mod-script-pipe.dll` lives).
3. Start Audacity, open **Edit → Preferences → Modules**, set `mod-remote-control`
   from *New* to *Enabled*, and restart.

Audacity requires that explicit opt-in for every module; nothing loads until you flip
it. If writing to `Program Files` is awkward, point the
`AUDACITY_MODULES_PATH` environment variable somewhere else instead.

One DLL covers the whole 3.7.x line: Audacity's module loader compares only the major
and minor version.

## Trying it out

The build artifact ships with [`tools/`](tools/), so the zip is self-contained:

| | |
|---|---|
| `audacity-remote.bat` | Interactive. `R` record, `S` stop, `Space` toggle, `G` status, `Q` quit |
| `audacity-remote-selftest.bat` | Scripted check — records briefly, polls status throughout, verifies the recording survives it |

While the interactive tool is connected, click Record in **Audacity's own
toolbar**. The event still shows up, because the module reports what Audacity is
actually doing rather than echoing back what it was told to do. That is the
behaviour the whole module exists for.

Or by hand, if you prefer:

```
ncat 127.0.0.1 51000
{"id":1,"cmd":"get_status"}
{"id":2,"cmd":"start_recording"}
{"id":3,"cmd":"stop"}
```

## Building

A module links against symbols exported by `Audacity.exe` (`ProjectAudioManager`
lives in `src/`, not in any shared library), and the installer ships no import
library. So it must be built inside a checkout of the matching Audacity source.

CI does this on a `windows-2022` runner, split across two workflows so ordinary
pushes don't pay for a full Audacity rebuild:

| Workflow | When | Does |
|---|---|---|
| [`build-sdk.yml`](.github/workflows/build-sdk.yml) | manual, or when the pinned tag changes | Builds Audacity in-tree, strips object files, publishes the build tree as a release asset `sdk-Audacity-3.7.8` |
| [`build-module.yml`](.github/workflows/build-module.yml) | every push | Restores that tree and builds only the DLL |

The SDK bundle is the *real* CMake build tree, not a reconstruction — the module
job drives the same generated project files with
`/p:BuildProjectReferences=false`, so no compile flags are re-derived or
hand-maintained anywhere, and the two builds cannot drift.

Two things make that work. Absolute paths are baked into `CMakeCache.txt` and
every `.vcxproj`, so both jobs use an identical workspace layout — the manifest
records the path and the module job refuses to build if it differs. And a fresh
checkout stamps every Audacity source with today's date, which would make MSBuild
consider the whole tree out of date, so sources are backdated below the SDK's
generated files.

**Adding or removing a module source file requires re-running `build-sdk`**, since
the SDK's project files list them. The module job hashes
`mod-remote-control/CMakeLists.txt` against the manifest and fails with that
instruction rather than silently producing a DLL missing your new file. Editing
existing files needs nothing.

To reproduce locally on Windows with Visual Studio 2022:

```powershell
git clone --branch Audacity-3.7.8 --depth 1 https://github.com/audacity/audacity
./scripts/link-into-audacity.ps1 -AudacitySource ./audacity -ModuleSource ./mod-remote-control

cmake -S audacity -B build -G "Visual Studio 17 2022" -A x64 `
      -DCMAKE_CONFIGURATION_TYPES=Release `
      -DAUDACITY_BUILD_LEVEL=2 `
      -Daudacity_has_url_schemes_support=On `
      -Daudacity_has_audiocom_upload=On
cmake --build build --config Release
```

The DLL lands in `build/Release/modules/` — alongside `Release/Audacity.exe`,
mirroring the `{app}\modules\` layout the installer produces. (No `bin/`
component: Audacity sets `CMAKE_RUNTIME_OUTPUT_DIRECTORY` to the build root.)

Two things matter for the DLL to load into a *stock* Audacity rather than only your
own build:

- **Release, not Debug.** Debug and release differ in CRT and iterator-debug
  settings, and a module must match the host. `Release` and upstream's
  `RelWithDebInfo` are compatible — both are `NDEBUG` with the `/MD` runtime.
- **Same feature flags as the official build**, since `#ifdef`-conditional members
  would otherwise change class layouts. Hence the two `audacity_has_*` options above.

## Tests

Everything that can be checked without Windows or an Audacity build:

```
./tests/run.sh
```

- **`protocol_test`** — the JSON wire format, pure and portable.
- **`server_test`** — `TcpServer`'s framing, reply routing, broadcast and
  shutdown, compiled against a POSIX shim for Winsock and run under
  ThreadSanitizer.
- **A syntax check** of the three Audacity-coupled files against stub headers
  mirroring the Audacity 3.7.8 signatures.

The stubs are a compile check, not a substitute for the real thing: they cannot
catch ABI problems, and they can drift from Audacity. CI against a real Audacity
build is authoritative. What they do catch is the ordinary kind of mistake —
they caught a forward declaration that had been placed inside the module's
namespace, which would have made the type not match the one `AudioIO` publishes.

## Scope

Deliberately small: `start_recording`, `stop`, `get_status`, plus pushed `transport`
events. Pause, play control, elapsed recording time, and track or device queries are
not implemented.

The Touch Portal plugin lives in a separate repository; `PROTOCOL.md` is the contract
between the two.

## Licence

This repository is MIT. Note that an Audacity module links against Audacity,
which is GPLv2-or-later, so a **distributed binary** of this module is covered by
the GPL. MIT is GPL-compatible, so that combination is fine — it just means the
`.dll` you hand to someone else carries GPL obligations even though the source
here does not.
