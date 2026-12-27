# Native movement trace helper

I recovered the complete selected `4146B100` trace helper as a shared-state
source entry. Its standalone strict Win32 Debug suite passes **4,833 checks**.
Fresh pinned-core traversal, source annotations and authored executed address
sets agree for all **132 instructions / 436 bytes / two CALL sites**. The
selected wrapper has 28 NOP bytes and one guarded ordinary successor; the
unsupported alternative stops after its actual PEB/checksum prefix.

`CandidateMovementTraceSharedNativeComponents` requires the existing pure PEB
provider, exact engine trace effect, live wrapper operands and shared numeric
backend. `trace_candidate_movement_4146b100_with_abi_ordinary` consumes the
actual issued CALL, ECX context and four physical start/end/mask/output formals.
It owns four saves, aligned 0x70-byte locals, the physical Ray stores and
untouched padding, direct cookie4 and RET16. Current returned ESP/EBP and
register/FP/FS0 availability remain observable through its real epilogue.

The surviving interface operand at `4146B288` is acquired lazily. Source
captures the virtual14 target after its actual argument PUSHes and before the
three-byte CALL at `4146B2C2`. The engine body remains an exact native effect;
there is no typed trace result or whole-output initialization. Cookie source
enters directly at `4146B2CB`, outside opaque handling.

Scalar, pair and packed operations retain their original memory widths,
selected shuffle lanes and live controls. UCOMISD at `4146B1D5` reads exactly
eight threshold bytes. Its one-instruction test adapter is local to the
standalone fixture, captures permitted flags/status and restores host controls.
Production contains no adapter or fixture symbols. This body has no x87
instruction or execution-origin argument.

Fixtures cover analytic Ray values and padding, equal/nonfinite comparisons,
all 16 caller stack residues, high packed lanes, masked MXCSR rounding/DAZ/FTZ
combinations, exact eight-byte and unaligned scalar operands, current returned
frames and lazy state, target/PUSH/CALL aliases, missing/short inputs, partial
stores, numeric/native failures and cookie/RET rejection. Independent review
and a separate strict rebuild found no actionable mismatch.

I later connected the [movement parent](../src/candidate_movement_shared_native.cpp)
to the generator through an optional shared-state component. The
[prediction test](../tests/prediction_join_tests.cpp) exercises that path
with supplied engine responses. Live bindings, fault handling and unwind
continuation remain open. The component tests use authored fixtures.
