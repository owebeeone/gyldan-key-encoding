# gyldan-key-encoding

Header-only C++23 ordered tuple encoding. Production headers depend only on the
C++ standard library. Keys are compared as unsigned bytes, with a shorter
matching tuple prefix first. The library also decodes tuples, reports the first
differing part, and constructs prefix and inclusive/exclusive range bounds.
It does not choose indexes or execute searches; [gyldan-query](../gyldan-query/README.md)
does.

## Build and test

Requires CMake 3.25+, a C++23 compiler and the host's selected build tool. Tests
use Python 3.9+ for the source-rule check and GoogleTest. Shared presets permit
downloading GoogleTest v1.17.0 at a pinned commit if no installed package exists.
Normal library consumers neither find nor download test dependencies.

```sh
cmake --preset debug
cmake --build --preset debug
ctest --preset debug

cmake --preset release
cmake --build --preset release
ctest --preset release
```

Choose a compiler/generator through environment variables or CMake arguments.
The presets leave generator selection to the host and use separate Windows and
Linux build directories. Visual Studio is supported as a multi-configuration
generator. A `sanitize` preset enables ASan/UBSan on compatible non-Windows hosts.

Run the configured development matrix from this repository with:

```sh
gyldan-gci --platforms rpi,win11-x64-ntfs,win10-x64-ntfs,macos-arm,macos-x86,wsl-gcc,wsl-clang --parallel
```

Each host/compiler is specified in the controller's private `~/.gci/config.yml`.
GCI runs Debug and Release plus the project-owned source/installed consumer
checks. An x86-64 build executed through Rosetta is emulated coverage.

## Use

```cpp
#include <gyldan/key_encoding/key_encoding.h>
namespace ke = gyldan::key_encoding;

ke::KeyWriter key;
key.integer(ke::SignedInteger64::from_native(6))
   .text("foo", ke::Direction::descending);

ke::KeyWriter other;
other.integer(ke::SignedInteger64::from_native(6))
     .text("fooex", ke::Direction::descending);

const auto result = ke::compare_parts(key.bytes(), other.bytes());
// result.ordering == std::strong_ordering::greater
// result.stop == ke::ComparisonStop::different_part
// result.part->native() == 1; result.matched_parts.native() == 1
```

Part positions are zero-based semantic quantities. The result has a named case
for equal tuples, differing parts, and either tuple ending at a matching prefix.
Equal keys have no differing part. `last_matched_part()` is absent if no complete
part matched. Prefix-ending results name the next part present only in the
longer tuple. `compare_parts` walks tags, lengths and text escapes without
allocating or constructing decoded strings/integers; it requires canonical
tuple inputs. Use `validate` once for untrusted bytes. A comparison may stop
without validating a suffix. `compare` is a separate nonthrowing raw byte
comparison that also accepts scan sentinels. Neither comparator evaluates an
AND of predicates on different fields; a caller combines seeks and scans.

## Values and ownership

The eight part kinds are none, boolean, integer, binary64 float, binary text,
explicit null, UUID and an unsigned 64-bit number. All accept an independent
ascending/descending direction. Integer five and bigint five have one form;
float five, text five and the separate fixed-width number kind remain distinct.
Text accepts arbitrary bytes, including zeros; it is not a C string. NaN has no
key, both floating zeros encode identically, and infinities are supported.

Arbitrary integers enter as `integer(Sign, MagnitudeView, Direction)` with the
magnitude least significant byte first. Padded/empty/all-zero input normalizes.
This is the byte order exported by the working `gyldan-bigint` repository; the
consumer adapts its sign by meaning and passes the bytes unchanged. There is
no bigint include or link dependency. `IntegerPart` returns the same canonical
sign/magnitude and an optional `SignedInteger64` whenever the value fits.

`KeyWriter::bytes()` borrows storage until mutation/destruction. `take()`
transfers the owning vector and resets the writer. `KeyReader` borrows a key
that must outlive it; decoded text and magnitudes own their memory. A failed
append preserves the preceding tuple, and a failed read preserves the cursor.
`BasicKeyWriter<Traits>` and `BasicKeyReader<Traits>` take semantic types and
allocators from traits; tests substitute an allocation-failing binding.

`end_of_prefix(P)` returns the exclusive upper sentinel for all tuples starting
with complete leading tuple P. `make_range` accepts P, optional `RangeEnd`
objects (each exactly one writer-produced part plus inclusion), and the ranged
part's direction. It returns a half-open `KeyRange` or `std::nullopt` for an
empty/inverted interval. It supports arbitrary trailing owner parts and swaps
logical endpoints for descending ranges. Bounds are byte sentinels, not keys
to decode. Null-reference encoding remains deferred under KEY-27.

## CMake consumers

```cmake
add_subdirectory(path/to/gyldan-key-encoding)
target_link_libraries(my_target PRIVATE gyldan::key_encoding)
```

Or install using `cmake --install build/debug-Linux --prefix /chosen/prefix`,
then consume with:

```cmake
find_package(gyldan-key-encoding 0.1 CONFIG REQUIRED)
target_link_libraries(my_target PRIVATE gyldan::key_encoding)
```

The build directory depends on the chosen host/preset. Both consumer forms are
tested with independent translation units and no GoogleTest dependency.

Portable vectors are in [tests/data/keys.tsv](tests/data/keys.tsv).
[REQUIREMENTS.md](dev-docs/REQUIREMENTS.md) defines the byte format and
[DESIGN.md](dev-docs/DESIGN.md) describes the design. See
[VALIDATION.md](dev-docs/VALIDATION.md) for actual test results and limitations.
