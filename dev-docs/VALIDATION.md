# Implementation validation

16 November 2026. Implemented fresh from the current requirements. Remote
scratch implementation material was not copied or used to construct this code.

The final implementation passes all 17 CTest entries, including 46 independent
golden vectors under both allocator bindings, 30,000 randomized tuple comparisons and round trips, integer
length transitions through 4,096 magnitude bytes, every named malformed-key
reason in both directions, all range endpoint inclusions/directions, allocation
failure guarantees, allocation-free comparison, header isolation and separate
source/installed-package consumer checks.

## GCI results

The full matrix was executed through the installed `gyldan-gci` CLI. All seven
platforms pass Debug and Release: 14 configurations, each with 17 passing CTest
entries (238 top-level test executions). An additional Clang 18 ASan/UBSan run
passes all 17 entries. Each configuration also runs independent source and
installed-package consumer builds/tests through CTest. Every public/detail
header is compiled independently, and two translation units verify linkage.

| Platform | Compiler | Debug | Release |
| --- | --- | --- | --- |
| Pi ARM64 Linux | GCC 14.2.0 | Pass | Pass |
| WSL x86-64 Linux | GCC 14.3.0 | Pass | Pass |
| WSL x86-64 Linux | Clang 18.1.8 | Pass | Pass |
| Dabeest x86-64 Windows | MSVC 19.44.35228.0 | Pass | Pass |
| Magenta x86-64 Windows | MSVC 19.33.31630.0 | Pass | Pass |
| Mac ARM64 | AppleClang 21.0.0.21000099 | Pass | Pass |
| Mac x86-64 target, through Rosetta | AppleClang 21.0.0.21000099 | Pass | Pass |

The x86-64 Mac run is emulated on Apple Silicon, not native Intel hardware.
The GitHub Actions workflow includes native Intel Mac coverage, but has not
been run on GitHub as part of this local implementation task.

Controller reports are retained privately under `~/.gci/runs/`:

- Matrix: `20261116-173537-sbb67rlb`.
- ASan/UBSan: `20261116-173537-olddgxmt`.
- Both tested snapshot `56bd5fde3466dae528be29d30e4bce376d7ccb46a9404306340502b2b0db7459`.

Subsequent changes only record validation/documentation; no implementation or
test source changed after these successful runs. Earlier Windows debug failures
were traced to injecting allocator faults into STL iterator proxies, and the
test binding now injects only element-storage failures. The allocation-counting
shim supplies matching ordinary and nonthrowing allocation/deallocation forms;
sanitizers pass with mismatch detection enabled.

## Requirement evidence

| Requirements | Executable evidence |
| --- | --- |
| KEY-1 | Header isolation and source/installed consumers link only `gyldan::key_encoding`; production includes contain no other Gyldan component. |
| KEY-2, 13, 16, 26 | `Integers.*`: signed limits, normalized/padded/zero magnitude input, unchanged least-significant-first byte input/output, values beyond int64, short/extended lengths and 4,096-byte integers. |
| KEY-3, 10–12, 14–15 | `Vectors.*`, `Floats.*`, `Properties.*`: portable exact bytes, all kinds, binary text, signed/floating edges and independent semantic tuple order. |
| KEY-17–19 | `Comparison.*`, `Properties.*`, `Resources.DirectComparisonDoesNotAllocateWithDefaultBinding`: exact stopping-part/matched-count/end outcomes, unequal lengths, embedded zeros, no boundary cache, and measured zero allocations. |
| KEY-20–25, 28 | `Vectors.*`, `Properties.*`: every kind/direction, mixed tuple round trips, kind distinctions and canonical integer representation. The engine's model/position/reference adapters remain consumer-owned. |
| KEY-30–32 | `Bounds.*`: owner suffix uniqueness, prefix sentinels, inclusive/exclusive endpoints, equal/inverted bounds, unbounded ends and ascending/descending ranges. |
| KEY-40–42 | `Faults.*`, `Floats.*`, `Resources.*`: exact fault reasons in both directions, bounded huge-length refusal before magnitude allocation, NaN writing faults and unchanged writer/reader state on failures. |

The optional boundary index and optional byte-region diagnostics are not
implemented; direct field-aware comparison requires neither. The field-aware
implementation scans the complete structure of each encountered part, including
the first differing part, without constructing decoded values. This may examine
more bytes than raw comparison that stops at the earliest differing byte.

Production code is standard-library-only. Working bigint is accepted as given;
the encoder accepts its sign/magnitude representation through primitive inputs,
without introducing a production dependency. Engine adapter integration remains
the engine owner's verification. KEY-27 remains explicitly deferred. Optional
boundary caches and byte-region diagnostics are not first-build prerequisites.
