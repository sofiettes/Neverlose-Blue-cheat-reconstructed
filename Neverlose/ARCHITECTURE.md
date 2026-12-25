# Architecture and terminology

This repository contains a usable binary-backed runtime and an unfinished
source reconstruction. They share historical behavior and evidence, but are
different build products.

| Layer | Start here | Responsibility |
| --- | --- | --- |
| Product UI | `launcher/src`, `launcher/src-tauri` | Frontend and local process lifecycle |
| Local storage/service | [storage contracts](../runtime/STORAGE.md), `runtime/server/rust-server`, `shared/cloud-profile` | Persistent profiles and local service contracts |
| Historical runtime | `runtime/neverlose` | Wrapper around the separately supplied original core |
| Reconstructed components | `Neverlose/include/fc`, `Neverlose/src` | Selected algorithms and their explicit dependencies |
| Native instruction source | `*_native.cpp`, `*_shared_native.cpp` | Register, stack, flag and call-order fidelity for selected original paths |
| Validation and provenance | `Neverlose/tests`, `Neverlose/research-tools`, `Neverlose/recovered` | Authored fixtures, source identity and bounded evidence |

## Reading a reconstructed component

Read its header and linked research note before its native instruction source.
For example, `include/fc/candidate_history.hpp` describes the history interfaces;
`research-tools/CANDIDATE_HISTORY.md` explains scope and integration. The
corresponding implementation keeps exact data-flow details that a conventional
high-level rewrite could accidentally erase.

Common terms in those notes:

- **Ordinary source** models the supported, selected behavior. It does not claim
  every cold/error path, full runtime acquisition, or complete game integration.
- **Baseline/operative route** uses the explicitly documented historical input
  bindings for that component. It is not a claim that the full runtime has been rebuilt.
- **Native/shared-state route** retains physical register, stack, partial-write,
  FP and call-timing state. Address labels and individual instruction comments
  make source/evidence comparison possible; they are not public gameplay APIs.
- **Effects/bindings** expose external inputs or engine calls that remain
  explicit dependencies. A fixture result at a boundary is not recovered code
  for the missing dependency.
- **Check count** means assertions or finite checks in a named suite. It is not
  a whole-core percentage, an independent gameplay-test count, or runtime acceptance.

Names are historical and individual headers define their exact contract. Do
not infer that every file ending in `native` can be loaded as a DLL or that two
routes with similar names have interchangeable ABI behavior.

## Making changes

Keep user-facing changes in the product/service layers when possible. For a
reconstructed algorithm, start from its observable contract and support bounds;
preserve instruction/source evidence in the native layer. Do not silently
replace exact register/FP semantics with a cleaner-looking approximation.

Use the [source-only smoke build](BUILDING.md#supported-source-only-smoke-build)
for a first check, then run the component's documented tests. Larger historical
recipes remain in [BUILDING.md](BUILDING.md) and [VALIDATION.md](VALIDATION.md).
The [offline CRT model](src/crt_model/README.md) has its own source map and
fixture. The [progress tables](research-tools/crt-progress/README.md) track
the cumulative inventory. [RESEARCH_HISTORY.md](../RESEARCH_HISTORY.md)
retains the longer milestone narrative.
