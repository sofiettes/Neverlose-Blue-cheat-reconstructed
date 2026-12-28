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

## What to include

- Describe the behavior you changed, what the component supports and how
  you tested it. Identify which findings came from fixtures, static analysis
  or isolated native observations.
- Follow [BUILDING.md](BUILDING.md) and run the checks for the component
  you changed. Explain any checks you could not run.
- Keep claims within the scope of the evidence. A sampled comparison, a
  mock lifecycle test or a successful build cannot establish full
  compatibility. The excluded exponent table still blocks a full build.

## Test inputs and files

- Use disposable configuration files and authored test targets. Leave
  installed software and user data intact. Keep the default build and
  tests independent of original binaries.
- Give research utilities explicit input paths and write only to the
  chosen output directory.
- Keep proprietary binaries, copied or decompiled proprietary code,
  protected payloads, restricted assets and unrelated research out of
  contributions. Document any uncertainty about a component's origin
  before including it.
- Remove credentials and personal machine identifiers before submitting.
