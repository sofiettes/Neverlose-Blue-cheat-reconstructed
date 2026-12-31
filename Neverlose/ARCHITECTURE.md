# Architecture and terminology

I maintain the historical binary-backed runtime and the unfinished
source reconstruction as separate build products. The
[verification review](research-tools/offline-results/VERIFICATION.md)
explains what I can establish from package identity, archived reports
and synthetic tests.

| Layer | Start here | Responsibility |
| --- | --- | --- |
| Product UI | `launcher/src`, `launcher/src-tauri` | Frontend and local process lifecycle |
| Local storage/service | [storage contracts](../runtime/STORAGE.md), `runtime/server/rust-server`, `shared/cloud-profile` | Persistent profiles and local service contracts |
| Historical runtime | `runtime/neverlose` | Wrapper around the separately supplied original core |
| Reconstructed components | `Neverlose/include/fc`, `Neverlose/src` | Selected algorithms and their explicit dependencies |
| Native instruction source | `*_native.cpp`, `*_shared_native.cpp` | Register, stack, flag and call-order fidelity for selected original paths |
| Validation and provenance | `Neverlose/tests`, `Neverlose/research-tools`, `Neverlose/recovered` | Authored fixtures, source identity and bounded evidence |

## Offline models and tests

For a first read, open a test and find the inputs it supplies. Follow
the public interface into the implementation when you need the exact
order of operations. The [comparison tables](research-tools/offline-results/README.md)
give the measured outcomes and the limits of each run.

| Question | Interface | Implementation | Example |
| --- | --- | --- | --- |
| What can a text listener see after import? | [Typed fields and callbacks](include/fc/text_setting_import.hpp) | [Binding rebuild and notification](src/text_setting_import.cpp) | [Import tests](tests/text_setting_import_tests.cpp) |
| What remains when a text field conversion stops? | [Stop and field](include/fc/text_setting_fields.hpp) | [Synthetic field reader](src/text_setting_fields.cpp) | [Partial rows and callbacks](tests/text_setting_fields_tests.cpp) |
| How does the worker call the condition, member and filter helpers? | [Worker inputs](include/fc/point_worker.hpp) | [Worker](src/point_worker.cpp) | [Call order and tests](research-tools/WORKER_CALLS.md) |
| Which candidates reach the selector? | [Caller inputs and results](include/fc/candidate_selection_corridor.hpp) | [Construction and selection](src/candidate_selection_corridor.cpp) | [Builder tests](tests/candidate_builder_tests.cpp) |
| How do I read a record? | [Resolver](include/fc/resolver.hpp) | [Record access](src/resolver.cpp) | [Resolver tests](tests/resolver_tests.cpp) |
| Which snapshot does a replay use? | [Replay input](include/fc/resolver_replay.hpp) | [Replay](src/resolver_replay.cpp) | [Synthetic snapshots](tests/resolver_replay_tests.cpp) |
| What changes a matrix row? | [Preparation](include/fc/resolver_preparation.hpp) | [Preparation steps](src/resolver_preparation.cpp) | [Paired cases](tests/projection_output_cases.hpp) |
| Where do the prediction steps meet? | [Movement inputs](include/fc/candidate_movement_shared_native.hpp) | [History generator](src/candidate_history_generator_shared_native.cpp) | [Combined test](tests/prediction_join_tests.cpp) |
| Which cases share point parameters? | [Point inputs](include/fc/point_parameter.hpp) | [Parameter calculation](src/point_parameter.cpp) | [Parameter tests](tests/point_parameter_tests.cpp) |
| Which state changes in a pass? | [Owner inputs](include/fc/antiaim_owner.hpp) | [Owner](src/antiaim_owner.cpp) | [Owner tests](tests/antiaim_owner_tests.cpp) |

Use the [offline target](BUILDING.md#offline-component-tests) to run
these tests. I keep supplied snapshots, callbacks and virtual addresses
explicit so a reader can see which inputs come from the fixture.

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
