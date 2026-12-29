# Third-party notices

## LuaJIT candidate

I pinned the [LuaJIT source subset](third_party/luajit-candidate) to
upstream commit `1c279127050e86e99970100e9c42e0f09cd54ab7`.
The [source manifest](third_party/luajit-candidate/SOURCE_MANIFEST.json)
records the archive identity and 209 source and notice files.

I retained the complete [COPYRIGHT](third_party/luajit-candidate/COPYRIGHT)
file, including Mike Pall's LuaJIT notice, the Lua.org/PUC-Rio notice and
the dlmalloc statement. I also kept the individual source headers and
DynASM notices. The applicable notices grant MIT terms to the covered
sources. I have yet to establish an exact match to the historical runtime.

## Microsoft Detours candidate

I pinned the [Detours source subset](third_party/detours-candidate)
to the official v4.0.1 commit `e4bfd6b03e50de46b47abfbd1e46b384f0c5f833`.
The [source manifest](third_party/detours-candidate/SOURCE_MANIFEST.json)
identifies 16 unmodified source and notice files, including Microsoft's
original [MIT license](third_party/detours-candidate/LICENSE.md),
README and copyright headers.

The upstream README links to `LICENSE.txt`. I added a
[byte-identical copy](third_party/detours-candidate/LICENSE.txt)
at that path to keep the link working. The manifest still describes
the original 16 files.

## Project and unresolved components

I publish the project source and the 33 authored models under the
[root GPL-3.0 license](../LICENSE). The upstream licenses cover their
respective sources. The historical wrapper, launcher and service
sources are under [runtime](../runtime) and [launcher](../launcher).

I exclude the proprietary exponent table, original core and helper
binaries, private seed inputs and undocumented snapshot assets.
[Provenance](PROVENANCE.md) explains the build and release limitations.

MSVC, the Microsoft C++ runtime, Windows SDK, CMake and Python are
external prerequisites. I keep their installations and binaries
outside this source tree.
