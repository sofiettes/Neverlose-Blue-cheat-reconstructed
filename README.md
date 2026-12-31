# Neverlose

I keep the launcher, local server, historical CS:GO runtime wrapper and
experimental native source reconstruction in this repository.

The playable runtime still uses the original precompiled core.
An excluded data table and unfinished runtime integration block the
full reconstructed DLL. I test the independent source components separately.

## Current source and results

Start with the [29 December verification review](Neverlose/research-tools/offline-results/VERIFICATION.md).
I found the same reference image in four local packages. Only the local
2.0.1 ZIP matched the GitHub asset digest I checked on that date.

| What I checked | Where to look |
| --- | --- |
| Which results came from offline fixtures and which inputs repeat | [Comparison tables](Neverlose/research-tools/offline-results/README.md) and [replay results](Neverlose/research-tools/offline-results/VERIFICATION.md#replay-results) |
| How rounding changes an interpolation or a sign choice | [256 interpolation examples](Neverlose/research-tools/offline-results/README.md#rotation-near-opposite-quaternion-signs) and [addition order](Neverlose/research-tools/offline-results/VERIFICATION.md#rotation-comparisons) |
| How closely the numerical results match independent calculations | [SSE2 comparisons](Neverlose/research-tools/offline-results/MATH.md#native-sse2-results) and [x87 rounding](Neverlose/research-tools/offline-results/ROUNDING.md) |
| What a text listener sees after an import | [Key bindings and callback order](Neverlose/research-tools/text-setting-import/README.md) and [570 synthetic cases](Neverlose/research-tools/text-setting-import/reference/README.md) |
| What happens when a text field has the wrong type | [Partial bindings and 60 reference cases](Neverlose/research-tools/text-setting-import/FIELDS.md) |
| How the worker and selector use their inputs | [Four worker calls](Neverlose/research-tools/WORKER_CALLS.md), [two selection paths](Neverlose/research-tools/CANDIDATE_BUILDER.md#from-construction-to-selection) and [offline tests](Neverlose/BUILDING.md#worker-and-selection-tests) |
| Which source components have independent tests | [Source map](Neverlose/ARCHITECTURE.md#offline-models-and-tests), [offline checks](Neverlose/BUILDING.md#offline-component-tests) and [GitHub test history](Neverlose/VALIDATION.md#github-checks-at-9565aab) |
| Which research counts I can verify from this checkout | [Public checks](Neverlose/research-tools/offline-results/VERIFICATION.md#repeating-the-public-checks) and [C runtime inventory](Neverlose/research-tools/crt-progress/README.md) |

Thanks to [Munu-1337](https://github.com/Munu-1337) for the text setting
reader and replays, for making the configuration tests available offline,
and for connecting the worker, filters, builder and selector. I appreciate the smaller
contributions along the way, too.

## Download

[Release 2.0.2](https://github.com/sofiettes/Neverlose-Blue-cheat-reconstructed/releases/tag/v2.0.2-neverlose)
updates SuperToss and Auto Throw. Both features are out of WIP.
See the [changelog](CHANGELOG.md#202) for the air-strafe preview and release timing fixes.

For an existing installation, download `Neverlose-2.0.2-Windows-Update.zip`.
Close the game and tools, back up your DLL and `nl_cloud`, then replace
only `neverlose.dll`. Keep the existing server, injector and profiles.

The [2.0.1 release](https://github.com/sofiettes/Neverlose-Blue-cheat-reconstructed/releases/tag/v2.0.1-neverlose)
has the full Windows package. A supported legacy CS:GO installation is required.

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

I use Python 3.12 in [CI](.github/workflows/source-smoke.yml).
Run the same Python checks from the repository root.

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
source identities, standalone stream tests, the Win32 smoke and offline
targets, shared profiles, the server library and launcher lifecycle contracts. The original
core and gameplay remain outside these tests.

## Reading and contributing

Start with the [architecture and terminology](Neverlose/ARCHITECTURE.md) and
[contribution guide](Neverlose/CONTRIBUTING.md). The address-labelled native
source preserves instruction order, register/stack effects and evidence links;
it is intentionally different from a high-level gameplay implementation.

The [C runtime inventory](Neverlose/research-tools/crt-progress/README.md)
covers **33,008 distinct instruction locations in 89,807 bytes**.
[Checkpoint 87](Neverlose/research-tools/crt-progress/README.md#single-precision-exponential-and-scaling)
adds 199 locations in 548 bytes to the inventory. The model for that
checkpoint remains outside this checkout.

For the published source at checkpoint 86, I traced how eight routines
[combine floating-point status flags and report errors](Neverlose/research-tools/crt-progress/README.md#floating-point-status-and-error-reporting).
They add 330 locations in 780 bytes. The
[validation notes](Neverlose/VALIDATION.md#floating-point-status-at-checkpoint-86)
cover the 26,952 direct cases per build and the remaining limits.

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
