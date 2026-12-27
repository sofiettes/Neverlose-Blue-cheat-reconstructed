# Neverlose

Launcher, local server, historical CS:GO runtime wrapper, and experimental
native source reconstruction.

The playable runtime still uses the original precompiled core. The reconstructed
source is **not a complete replacement core**: its full DLL is blocked by an
excluded data table and unfinished runtime integration. Independent source-only
components have their own supported build and test paths.

## Download

I'm preparing **2.0.1** with SuperToss, Auto Throw and scoreboard updates.
The release is still a draft with no downloadable bundle attached. See the
[2.0.1 changelog](CHANGELOG.md) for the changes and current testing status.

Download `Neverlose-1.1.6-Windows.zip` from
[release 1.1.6](https://github.com/sofiettes/Neverlose-Blue-cheat-reconstructed/releases/tag/v1.1.6-neverlose),
extract the complete `Neverlose` folder and run `NeverloseLauncher.exe`.
The portable bundle includes the launcher, local server, DLL and injector;
a supported legacy CS:GO installation is still required.

Before updating, close the game, launcher and server, back up `nl_cloud`, and
replace only runtime files. Keep profiles and data links. The release ZIP
contains no personal profiles. The 1.1.4/1.1.5 release pages retain their
corresponding `-neverlose` source tags and historical snapshots.

## Components and build status

| Component | Source / instructions | What is supported |
| --- | --- | --- |
| Desktop launcher | [launcher](launcher/README.md) | Svelte/Tauri frontend and Windows executable; runtime companions are separate |
| Local server/parser | [runtime/server/rust-server](runtime/BUILDING.md#server) | Rust service; authored tests can run without the original core |
| Wrapper/injector | [runtime](runtime/BUILDING.md#wrapper-and-injector) | Historical C++ source; original core and private runtime inputs are separate |
| Native grenade features | [SuperToss and Auto Throw](runtime/native-menu/README.md) | Standalone MSVC Win32 component builds and fixture tests; supplied host integration is separate |
| Scoreboard features | [equipment and shared badges](runtime/scoreboard/README.md) | Standalone MSVC Win32 component builds, fixture tests and Node renderer tests |
| Native reconstruction | [Neverlose](Neverlose/BUILDING.md) | Source-only smoke tests and selected component tests; full Core/DLL remains unavailable |

## Development quick start

Python checks, from the repository root:

```powershell
python -m unittest discover -s tests -v
python -m unittest discover -s Neverlose/tools/tests -v
python Neverlose/tools/check_source_boundary.py
```

For the supported MSVC Win32 source-only smoke build:

```powershell
.\Neverlose\build.ps1
```

The script selects an installed Visual Studio 2022 or 2026 toolchain and builds
only the smoke target. It does not launch a game, server, injector or original
core. See [native build options](Neverlose/BUILDING.md#supported-source-only-smoke-build)
for explicit generators, presets and larger component checks.

Launcher frontend checks use Bun, Rust, the Windows SDK and MSVC tools:

```powershell
cd launcher
bun install --frozen-lockfile --ignore-scripts
bun run check
bun run build
```

Use [launcher build instructions](launcher/README.md#build) to compile the
Windows executable and [runtime instructions](runtime/BUILDING.md) for server
and wrapper prerequisites. Full-runtime packaging requires separately supplied
inputs; it is not part of the source-only smoke job.

[Source-only CI](.github/workflows/source-smoke.yml) checks Python contracts,
source identities, standalone stream tests, the Win32 smoke target, shared
profiles, the server library and launcher lifecycle contracts. The original
core and gameplay remain outside these tests.

## Reading and contributing

Start with the [architecture and terminology](Neverlose/ARCHITECTURE.md) and
[contribution guide](Neverlose/CONTRIBUTING.md). The address-labelled native
source preserves instruction order, register/stack effects and evidence links;
it is intentionally different from a high-level gameplay implementation.

The [December 27 CRT inventory](Neverlose/research-tools/crt-progress/README.md)
covers **32,479 distinct instruction locations** across 88,479 bytes.
In checkpoints 83 through 85 I traced how the runtime
[scales, classifies and converts floating-point values](Neverlose/research-tools/crt-progress/README.md#scaling-classification-and-conversion).
These ten entries add 390 locations in 985 bytes. The
[validation notes](Neverlose/VALIDATION.md#floating-point-checks-at-checkpoints-83-through-85)
explain how I tested the results and which cases still need work.

Checkpoints 68 through 81 cover 56 routines for opening files, managing
descriptors, closing streams, replacing buffers and
[reading bytes](Neverlose/research-tools/crt-progress/README.md#attaching-a-descriptor-and-reading-a-byte).
Together they add 2,139 locations in 5,886 bytes.
The [math and context baseline](Neverlose/research-tools/RECONSTRUCTION_PROGRESS.md)
is included once. These figures cover selected C runtime routines. Whole-program
coverage and the completion date remain unknown.

The [standalone C++20 stream examples](Neverlose/research-tools/crt-streams/README.md)
include 14 tests. The [descriptor table example](Neverlose/research-tools/crt-streams/table/README.md)
shows why startup can succeed even when a request for more space fails.
The [encoding checks](Neverlose/research-tools/crt-streams/modes/README.md#checking-an-encoding)
cover the three supported encoding names and their terminators.
The [selector tests](Neverlose/research-tools/crt-streams/selector/README.md)
show why a successful comparison can still leave a slot in another caller's hands.
The [descriptor example](Neverlose/research-tools/crt-streams/descriptor/README.md)
shows why cleanup needs the original descriptor number even when opening a file fails.
The [position example](Neverlose/research-tools/crt-streams/position/README.md)
shows how the same return value can signal a valid negative offset or an overflow.

The [reader results](Neverlose/research-tools/crt-progress/README.md#reading-a-single-byte)
show why a read can return zero while leaving Ctrl-Z in the buffer. The public
tests check the recorded outcomes without needing the original binary.

- [Offline CRT model](Neverlose/src/crt_model/README.md) walks through a buffered
  write and maps the source directories.
- [Build the CRT tests](Neverlose/BUILDING.md#offline-crt-tests) to run the
  synthetic stream, context and math reporter suites.
- [Reconstruction history](RESEARCH_HISTORY.md): the complete previous README,
  preserving every milestone, checkpoint link and count.
- [Validation archive](Neverlose/VALIDATION.md): historical tests and their limits.
- [Combat map](Neverlose/research-tools/COMBAT_FRONTIER.md): known component relationships.
- [Research utilities](Neverlose/research-tools/README.md): explicit external inputs
  and provenance; original binaries are not default test dependencies.

## Support me

The launcher has copy buttons for the public addresses on
[my profile](https://e-z.bio/sofiette). The historical README retains the
published address table; the application does not fetch addresses or initiate
transactions.

## License and provenance

Project source is provided under [GPL-3.0](LICENSE). Distinct third-party
components retain their own licenses and notices; see
[third-party notices](THIRD_PARTY_NOTICES.md). Upstream names and authorship
notices remain intact. The imported runtime snapshot is recorded in
[its manifest](runtime/IMPORT_MANIFEST.json).

Publishing wrapper, launcher and server source does not make the original
closed-source core open source or establish rights to redistribute it.
