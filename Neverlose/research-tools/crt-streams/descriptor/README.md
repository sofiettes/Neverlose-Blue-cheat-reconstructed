# Descriptor validation and cleanup

This standalone C++20 example follows the ordinary return paths for byte and
wide requests. A numeric token represents a path. A supplied function returns
a synthetic descriptor, acquisition marker, status and flag byte. The model
opens no files and takes no operating system locks.

## A failed open

The [example](example.cpp) receives descriptor 65 with status 13, acquisition
marker 2 and flags 0xDB. It prints this sequence.

```text
Write the invalid descriptor
Receive descriptor 65
Store flags 0xda at page 1, byte 96
Release descriptor 65
Write the invalid descriptor
Return status 13
```

Descriptor 65 is the second row on page 1. Each page holds 64 rows. A row is
56 bytes long and its flag byte is at offset 40. Clearing bit zero changes
0xDB to 0xDA. The caller still needs descriptor 65 during cleanup, so the final
sentinel write follows the release.

## Validation and release

- A missing output slot produces error 22 and an invalid-argument event.
  No output write, descriptor access or service call occurs.
- For a present output slot the caller writes 0xFFFFFFFF before checking
  the path. A zero path token is invalid.
- Any nonzero strictness value restricts permissions to bits 0x80 and 0x100.
  Unchecked requests pass all permission bits through.
- Any nonzero acquisition marker requires release. On success all flag bits
  are preserved. On failure an acquired row receives a flag write even when
  bit zero was clear already. Every service failure restores the sentinel.

[The model](descriptor.hpp) represents writes and callbacks as ordered events.
The operation returns normally in every scenario. The example makes no claim
about exception recovery, host file permissions or concurrent lock behavior.

## Build and test

[Build all examples and run the tests](../README.md#build-and-test) from the
parent directory. To print the example from there, run

```sh
ctest --test-dir build -C Release -R "^descriptor_example$" -V
```

[The tests](tests.cpp) compare 5,184 fixture combinations. They also check
8,192 row positions for each width with the low bit both set and clear,
for 32,768 additional checks. A stateful operation verifies that repeated
requests reuse the caller's service object.

Run `descriptor_tests --matrix` from the directory containing the executable
to print the varying inputs, final values and ordered events. All matrix
requests use open flags `0x80000008` and sharing mode `0x40`. A dash means
there is no output slot. Flags in the middle column show the original value
when the model made no flag write.

The [opening fixture](../opening/tests.cpp) uses the same model with a
different set of replies. Its outer caller receives the final status and
descriptor. It never publishes the temporary descriptor from a failed open.
