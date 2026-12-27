# Contributing

Project source is provided under the repository's [GPL-3.0 license](../LICENSE),
subject to the retained third-party notices. The original closed-source core,
private runtime inputs and excluded proprietary data are separate; publishing
this source does not establish rights to redistribute those inputs.

Start with the [architecture and terminology](ARCHITECTURE.md). The playable
binary-backed runtime and the experimental source reconstruction have different
build and integration boundaries.

Use the existing CMake targets and explicit experimental interfaces. For
new offline tests, pair the target and CTest name in
[OfflineChecks.cmake](cmake/OfflineChecks.cmake). Keep the public model,
the fixture supplying its environment and the reference comparison separate.

I use [clang-format](.clang-format) for authored C++ with four-space
indentation and a 104-column target. Keep the order of instructions,
includes and declarations. Check macro continuations and preserve the
line boundaries of inline assembly. Use the
[formatting revision list](../.git-blame-ignore-revs) when tracing older
changes with Git blame.

Preserve vendored sources, imported files and their original notices.
The [source check](tools/check_source_boundary.py) verifies their identities.
Update a hash manifest only after reviewing an intentional upstream change.

For implementation changes, describe the observable behavior, support boundaries and relevant tests. Distinguish independent fixtures, decoded static evidence and isolated native observations. Do not infer full compatibility from a sampled comparison, mock lifecycle test or successful compilation.

Use disposable configuration files and authored test targets. Do not overwrite installed software or user data. Research utilities should take explicit input paths and write only to a chosen output directory. No original binary is a default build or test dependency.

Do not contribute proprietary binaries, decompiled/copied proprietary implementation, protected payloads, restricted assets, credentials, personal machine identifiers or unrelated research. Record uncertain provenance before admitting a new component.

Follow [BUILDING.md](BUILDING.md), run the tests appropriate to the changed component, and describe any checks that could not run. A full build is currently blocked by an excluded exponent table; preserve that limitation in reports until resolved.
