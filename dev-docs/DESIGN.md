# gyldan-key-encoding design

Status: 16 November 2026. Implementation design for the first build. Requirement
semantics and byte forms come from [REQUIREMENTS.md](REQUIREMENTS.md); API
names, local wrapper types and module layout below are design proposals. No
code or runtime validation is claimed by this design document. The implemented
API is documented in [README.md](../README.md); actual build/test evidence is
recorded in [VALIDATION.md](VALIDATION.md).

## Purpose and boundary

This repository translates primitive values and tuples into canonical bytes
whose unsigned lexicographic order is the specified value order. It also reads
those tuples and constructs their scan bounds. It owns the encoding definition,
malformed-key errors, golden vectors and independent ordering tests.

Production dependencies are the C++ standard library only. In particular it
does not include gyldan-base, gyldan-bigint, gyldan-core, a tree or a database.
The engine consumes its bytes and adapts model values into its primitive input
types. The tree compares unsigned bytes and never interprets the parts.
GoogleTest and gyldan-testing are test-only dependencies under the workspace
test policy; neither is needed to include or use the encoder headers.

There is no storage, transaction, I/O, lock, random source, clock or global
registry here. The component does not select indexes, maintain them, name
instances, allocate database identifiers or define model-value equality.
Encoded keys are derived tree data, never logical journal record payloads.
Changing this encoding requires rebuilding affected trees from logical state;
it does not change the model record codec.

The implementation agent may create the library, vectors and tests in this
member. Provider changes and external repository edits require separate scope.
See [the shared brief](../../dev-docs/DESIGN_BRIEF.md) and
[contract ownership](../../dev-docs/DEPENDENCY_CONTRACTS.md).

## Contracts and ownership

The proposed public vocabulary is deliberately local to this library:

| Contract | Meaning and lifetime |
| --- | --- |
| `KeyWriter` | Mutable builder of one complete tuple. Appends whole parts, exposes a borrowed byte view, and transfers an owning `EncodedKey` on completion. |
| `EncodedKey` / `KeyView` | Owning canonical tuple bytes / borrowed view. A view expires on owner mutation or destruction. Empty tuple is valid. |
| `Part` | Decoded kind, direction and value. Text and magnitude results own their bytes; callers do not retain a pointer into a reader temporary buffer. |
| `KeyReader` | Reads one part at a time from a borrowed view that must outlive it. A complete validation operation consumes the entire tuple. |
| `Sign` / `Direction` | Two public signs, non-negative and negative; ascending and descending directions. Zero decodes with the non-negative sign. |
| `SignedInteger64`, `UnsignedWord64` | Library-local semantic scalar wrappers at the integer API boundary. |
| `MagnitudeView` | Borrowed least-significant-first magnitude, consumed during the append call; sign is a separate named input. |
| `IntegerPart` | An owning canonical least-significant-first magnitude and two-state sign, plus an optional signed 64-bit value exactly when representable. |
| `UuidBytes` | Exactly 16 uninterpreted bytes, with no dependency on the database UUID class. |
| `ByteCount`, `BytePosition` | Local named quantities for checked length arithmetic, reader position and diagnostic position. |
| `KeyRange`, `ScanBoundary` | An owned half-open byte interval, or a named empty range. Bounds are not keys and need not decode as tuples. |
| `PartPosition`, `PartCount`, `PartRegion` | Library-local semantic part positions/counts and a half-open byte region within one key. |
| `IndexedKey` / `IndexedKeyView` (optional) | Immutable owning key bytes plus per-part end offsets / a borrowed view of the same bytes and matching offsets; an optimization, not a comparator prerequisite. |
| `KeyComparison` | Whole-key ordering and the stopping part position, with matching leading-part count and an explicit equality, part-difference or left/right tuple-end outcome. Equality has no differing part; byte offsets/regions are optional diagnostics. |

The raw integer signatures in the requirements are marked proposed. The design
uses local semantic wrappers to respect the stated
[C++ interface rules](../../dev-docs/CPP_CODING_STANDARDS.md), without adding a
base dependency. Explicit conversion from host scalar/byte types is confined to
these boundary types, not spread through the encoder or engine call sites.
A proposed local `KeyTraits` supplies these semantic scalar and byte-position
types together with an allocation policy; default traits use only standard
library facilities. Tests substitute a bounded/failing policy without a
Gyldan dependency. The exact traits and wrapper construction spellings remain
local implementation choices.

Writer inputs are checked before their new part becomes visible. A rejected
value or allocation failure leaves the writer's preceding tuple unchanged.
Implement this by encoding into an append checkpoint or temporary part and
committing the new length only after success. If boundary metadata is retained,
commit its entry atomically with the bytes; allocation failure must preserve both.
Reader failure leaves its cursor
at the failing part's start. `compare` compares already supplied byte sequences
without decoding, allocation or exceptions; validation is a separate operation.

An owning encoded key can cross threads as an immutable value. Independent
writers/readers share no state; simultaneous mutation of one builder is the
caller's responsibility. This is a CPU-only library with identical output on
macOS, Linux and Windows. C++ templates are header-only and collaborators such
as a test allocation policy are substitutable.

## Scalar format and canonicality

The following tag assignment and payload forms are required by the local
requirements. The codec and golden vectors implement this definition; engine
adapters do not choose or expose a second set of primitive tags.

| Kind | Ascending tag | Ascending payload |
| --- | --- | --- |
| No value | `10` | None |
| Boolean | `20` | `00` false, `01` true |
| Integer | `30` | Sign, optional magnitude length and magnitude, as below |
| Float | `40` | Eight transformed IEEE binary64 bytes |
| Text | `50` | Escaped bytes followed by `00 00` |
| Explicit null | `60` | None |
| UUID | `70` | Exactly 16 bytes in supplied order |
| Fixed-width unsigned number | `80` | Exactly eight bytes, most significant first |

Ascending kind order is no value, boolean, integer, float, text, explicit
null, UUID, fixed-width number; descending reverses it. Integer and float
remain different kinds even when numerically equal. A boolean is not an integer. Text is arbitrary bytes:
no locale, Unicode normalization or UTF-8 validation participates in ordering.
UUIDs are ordered by their supplied bytes, without UUID-version interpretation.
The fixed-width number is a different kind from a general integer.

Every payload has a unique end. None/null have no payload; booleans, floats,
UUIDs and fixed-width numbers have fixed payload lengths; integers carry their
length; text has an escaped terminator. No complete encoding of one part is a
proper prefix of another complete part. This property is required by both
tuple concatenation and descending encoding.

### Integers

All integer entry points use one encoder. Public magnitude bytes are least
significant first. Remove zero bytes from their most-significant end, which is
the end of that input view. Empty and all-zero magnitudes become zero with
either public sign. The public sign has no third, zero state: the encoder
derives its internal zero sign byte from the normalized magnitude. Traverse
nonzero magnitude bytes in reverse order when writing the key; callers never
reverse the input. This is input normalization, whereas noncanonical *encoded
bytes* are refused by the reader.

Zero is sign byte `01` with no further payload. A nonzero positive integer has
sign byte `02`, followed by length and then nonzero-leading magnitude bytes in
most-significant-first order. A negative integer has sign byte `00`, followed
by the bitwise complement of the positive length and magnitude. The sign byte
itself is not complemented by the integer algorithm.

Lengths 1 through 254 occupy their single byte. A length of at least 255 is
`FF` plus eight bytes of unsigned length, most significant first. Extended
lengths below 255, length zero, leading zero magnitude, invalid sign or a
claimed magnitude beyond the remaining bytes are refused. Checked arithmetic
precedes any allocation; the supplied byte extent bounds reader work.

For signed 64-bit input, extract an unsigned magnitude without negating the
minimum signed integer in the signed domain. Feed that magnitude to the same
path as an arbitrary-sized input. Thus `1` by either input route has exactly
the same bytes, and there is no special short-integer key representation.

Decoding returns canonical least-significant-first magnitude bytes, with no
zero byte at their most-significant end, and the two-state sign. Zero has an
empty magnitude and non-negative sign. Compute the optional signed 64-bit
result using unsigned magnitude limits: positive magnitudes may reach
`INT64_MAX`, negative magnitudes may reach `INT64_MAX + 1`, and the latter
boundary constructs `INT64_MIN` without signed overflow. Every representable
value supplies the optional result, including zero and both extrema; values
one beyond either bound leave it absent.

Length is compared before magnitude, so positive magnitude order is numeric
order; complementing both reverses it for negatives. The signs place every
negative before zero and every positive after zero. Arbitrary magnitude length
is limited only by representable input length and available memory, not by an
arbitrary numeric precision cap.

### Floats

The supported scalar is IEEE 754 binary64. Statically verify the host `double`
properties required by the bit representation, then use bit copying rather
than aliasing through an incompatible pointer. This is a platform capability
check, not conditional compilation.

Reject every NaN before encoding. Normalize both zeros to positive zero.
For a nonnegative value set its sign bit; for a negative value complement all
64 bits. Write the transformed word most significant first. This orders
negative infinity, finite negative values, zero, finite positive values and
positive infinity correctly. Infinity is allowed; only NaN is excluded.

Decoding reverses the transformation and rejects NaN as `invalid_value` and
the alternate negative-zero form as `not_canonical`. The reader must not
silently normalize malformed bytes to a valid value, or distinct byte strings
would decode as the same key.

### Text and descending parts

Text bytes other than `00` are literal. Each `00` becomes `00 FF`; `00 00`
terminates the part. Any other byte after an escape-leading zero is a bad
escape. Reaching the end before the terminator is a truncated part.

To mark a part descending, complement its **entire ascending encoding**, tag
included. Descending tags are `EF`, `DF`, `CF`, `BF`, `AF`, `9F`, `8F`, and
`7F`, respectively; none is an ascending tag. The reader recognizes the exact
set of tags, uncomplements bytes as it reads the one part, and returns the
decoded value with `Direction::descending`. No part tag is `FF` in either
direction. No delimiter outside the complemented part is needed.

Because part encodings are prefix-free, complementing every byte reverses the
comparison for that part, including its kind order. It does not reverse tuple
length order or the order of neighboring parts. To obtain the order of a
particular tuple schema, callers choose each position's direction consistently.
The codec accepts and reads any per-part directions without knowing or
enforcing a table schema. Semantic ordering tests compare tuples under one
direction schema; round-trip tests also cover every mixed-direction form.

## Detailed comparison and field boundaries

KEY-17 through KEY-19 are first-build functionality. Preserve the simple raw
byte comparator; add a detailed comparison directly over canonical tuple bytes.
Both return the same unsigned lexicographic ordering. Detailed comparison adds
the evidence a caller needs to choose its next seek; it does not evaluate a
conjunction of field predicates or implement a zigzag search; gyldan-query
does both.

The baseline walks kind-specific structure while comparing bytes and tracking
the current part position. Integer magnitude lengths determine their boundaries;
text uses its escaped terminator; fixed-size kinds have known payload extents.
Descending tags and payloads are interpreted through the appropriate inversion.
There is no universal delimiter: two zero bytes in an integer or UUID are data,
not a text terminator. Text compares lexically, without a leading length;
integer lengths are part of numeric ordering. Compare encoded bytes so both
formats preserve their specified ordering. No strings or big integers need be
constructed, and no boundary array is required.

An optional optimization keeps an exclusive end offset for each part, outside the ordered key bytes.
Part starts are zero or the preceding end offset. One entry per part suffices
to map a differing byte to its containing part and to report the complete byte
region in each key. The writer records each boundary after committing the
complete part. A library operation also validates existing bytes and constructs
equivalent offsets by reading their structural boundaries. That operation
checks canonicality without constructing model values or adding a Gyldan
dependency; variable-size metadata allocation is permitted there.

If implemented, `IndexedKey` owns bytes and metadata together and exposes neither for unchecked
mutation. A borrowed `IndexedKeyView` must expire when its owner is mutated or
destroyed. External bytes require a stable lifetime and validated matching
metadata; do not accept an arbitrary caller-supplied offset array as trusted.
No offsets are embedded in the ordered bytes, so a tree may still store and
compare the canonical byte form alone. Reconstruction is available when a tree
stores no boundary metadata alongside it; direct comparison is also available.
Scan sentinels are not canonical tuple keys and use raw byte comparison rather
than the field-aware operation. Validate external bytes before treating them as
canonical keys; a comparator stopping early cannot validate an unvisited suffix.

For a byte difference, locate the earliest unequal byte and obtain its unsigned
ordering. Standard `memcmp` supplies only the sign, so a custom first-mismatch
routine (or a standard algorithm that returns iterators) must also locate the
byte. Track its part position through the structural walk, or map it through
optional boundary indexes. All complete preceding parts matched. The core
result is ordering plus that part position and an explicit result case; the
matching count also identifies the last fully matched part if any. Byte offset
and per-key part regions are optional diagnostics. Obtaining a full differing
region may require walking the remainder of that part after the first mismatch.
Do not mistake equal leading bytes inside a differing part for an
additional matched part. Canonical encodings make complete equal parts have
identical bytes, so their leading boundaries agree even if the differing
parts' lengths do not. Comparing with a descending part reports encoded order;
the direction schema and predicates remain the search caller's concern.

If all shared bytes match, equal lengths give the named equality outcome and
all parts matched. Otherwise valid prefix-free part encodings imply that the
shorter canonical tuple ended at a complete part boundary. Report left-ended
or right-ended and the number of matching parts. The longer key has a next
part region; the shorter key has no such region and there is no unequal byte
pair. An empty tuple follows the same rule, with zero matched parts and no last
matched part. No end condition is encoded as a magic byte/part position.

Detailed comparison allocates nothing and constructs no decoded values; parsing
tags, lengths and escapes to track field position is permitted. The first
implementation walks complete part structures in order, comparing their encoded
spans, and returns on the first differing part. It can therefore inspect the
remainder of that part beyond its earliest unequal byte. Optional boundary
metadata or a fused early-mismatch walk can optimize this later without changing
the required result. Neither is a first-build completion gate.
Exact API names remain proposed; typed result cases and local semantic
positions are required rather than a bare integer plus sentinel values.

## Tuples and scan bounds

`KeyWriter` alone concatenates parts; `KeyReader` alone splits them. There is no
tuple header or final tuple marker. Compare unsigned bytes until a difference,
then compare lengths if all shared bytes agree. Shorter tuples sort first when
they are a prefix of a longer tuple. Callers never build composite keys by
writing their own raw leading numbers.

The caller can provide a *leading tuple* with fewer parts than a full table key.
This means a prefix ending at a complete part boundary, not arbitrary truncated
integer/text bytes. Validate external prefixes before making their bounds.
For an encoded leading tuple `P`, the bounds are exactly:

`[ P, P || FF )`

The lower bound includes the tuple `P` itself. Every extension begins with a
part tag below `FF`; no nonmatching prefix falls in the interval. The upper
bound is a scan sentinel, not a valid encoded key. The empty leading tuple
gives the range of every key, from the empty tuple through the sentinel `FF`.

The range builder accepts a leading tuple, an optional lower/upper final-part
value, inclusivity, and that part's direction. It returns owned half-open byte
bounds or `EmptyRange`. In ascending order, writing `E(v)` for `P` followed by
the final part and `U(v)` for `E(v) || FF`:

| Requested logical boundary | Byte boundary |
| --- | --- |
| Inclusive lower `v` | `E(v)` |
| Exclusive lower `v` | `U(v)` |
| Inclusive upper `v` | `U(v)` |
| Exclusive upper `v` | `E(v)` |
| No lower bound | `P` |
| No upper bound | `P || FF` |

For a descending part, first exchange the logical lower/upper roles, retain
each endpoint's inclusivity, then use the same table in encoded order. Equal
exclusive endpoints or inverted byte bounds produce `EmptyRange`. This handles
every suffix, including an instance identifier after the ranged value; it does
not assume a successor value exists or increment an integer/UUID to find one.

An index can later use `(value parts, instance UUID)` or `(value parts, dense
number)` without losing duplicate indexed values. This repository supports
both and does not choose the engine's instance naming scheme. Query-index
implementation is deferred, while tuples, decoding and all these bounds are
first-build work.

## Engine adapter contract

The only production consumer is
[gyldan-engine](../../gyldan-engine/dev-docs/REQUIREMENTS.md). Its adapter owns
model-to-primitive conversion and the surrounding tuple schema. This component
requires no engine type or particular slot-table layout. The key-bearing part
has this required mapping:

| Database key | Primitive part |
| --- | --- |
| No key, for an unkeyed value | No value |
| Boolean | Boolean |
| Position or integer of any size | Integer |
| Float | Float |
| Text | Text |

A position and the same integer produce identical key parts, including across
64-bit and arbitrary-magnitude routes. An adapter must not add a discriminator
that separates those two representations. The integer 1, float 1.0, boolean
true and text `1` remain four different keys. Their ascending order, with no
key first, is no key, boolean, integer, float, text. The engine owns any
surrounding owner/property parts and proves that its complete slot encoding
preserves this key order within one property.

The integer boundary directly accepts the least-significant-first magnitude
and two-state sign semantics exported by
[gyldan-bigint](../../gyldan-bigint/dev-docs/REQUIREMENTS.md). An engine adapter
converts the library-local sign type by meaning and supplies the borrowed bytes
unchanged. It never reorders the magnitude or constructs an encoded zero sign.
This agreement does not add a bigint dependency to the encoder.

For model values, the primitive repertoire covers text, booleans, integers,
floats, explicit null and a present reference's UUID. The fixed-width number
also permits a future index to use a dense owner number. KEY-23 is read with
its explicit exceptions: NaN has no key (KEY-14 and KEY-42), and the part for a
reference without a target is deferred (KEY-27). This library is not the
lossless model-value or journal serializer: it canonicalizes float zero and
integer inputs as required, and does not preserve a model's integer storage
variant as a separate key kind.

Selecting the owner part of an index and the null-reference part together
remains deferred. No semantic discriminator scheme, nil-UUID reservation or
null-reference tuple convention is required for the first build. The engine
owns its adapter tests; this repository owns model-independent primitive
vectors. An integration fixture passes bigint bytes unchanged and checks the
key mapping above. This is consumer verification, not permission to change
engine implementation as part of this member's implementation.

## Fault model and resource behavior

`MalformedKey` carries a local `KeyFault`; a typed byte position is a proposed
additional diagnostic. The required reading reasons remain distinct:

| Reason | Refused representation |
| --- | --- |
| `unknown_kind` | A tag outside both exact direction tag sets, including the bound sentinel when read as a key. |
| `cut_short` | No bytes for a requested part; an incomplete payload, length or escape; any claimed magnitude length greater than the remaining bytes. |
| `invalid_value` | A boolean other than false/true; an integer sign outside the three encoded states; a nonzero integer with length zero; encoded NaN. |
| `not_canonical` | A leading zero in encoded magnitude; a complete long-form length from 1 through 254; encoded negative zero. |
| `bad_escape` | A complete text escape other than `00 FF` or the terminator `00 00`. |

The same classifications apply after uncomplementing a descending part. Reader
construction stores a bounded view; `next` parses only the next part and
returns its kind, direction and owned value. Calling `next` at end is
`cut_short`; `at_end` itself is a nonthrowing observation. Full validation reads
until `at_end` and rejects any trailing malformed bytes.

Decode an advertised integer length without narrowing or adding it to a
cursor. Compare it against the remaining byte count first. If it exceeds that
count, return `cut_short` even when near the largest 64-bit length, before
allocation or a native-size conversion. After this extent check, validate the
length form and magnitude, then allocate the owned result. This ordering
fulfills KEY-41 independently of host word size. Public variable-length
results may allocate on successful decoding; byte comparison never does.

Writing NaN raises this repository's own writing error with the separate named
reason `not_a_number` (the proposed names are `ValueHasNoKey` and `ValueFault`).
It must not become a reading fault or modify the preceding tuple. Padded and
signed-zero magnitudes are valid writer inputs and normalize rather than fail.
Allocation exhaustion may use the standard allocation exception; checked
capacity failure is a separate resource failure, never `cut_short` or a claim
that a valid value has no key. Exact resource-error spelling is a local design
choice. No error imports a database error class. The engine translates codec
errors at its public boundary where needed.

Encoding/decoding costs are linear in produced/consumed bytes. Text escaping
uses at most twice the input byte count plus tag and terminator. Integer work
is linear in magnitude length; no decimal conversion is involved. Builders
use amortized linear growth and reserve from checked part sizes. Prefix/range
construction copies only the leading prefix and endpoint parts. There are no
database-size or history-size costs hidden in this component.

## Modules and implementation sequence

Proposed header-only modules separate concepts rather than implementation size:

| Module | Responsibility |
| --- | --- |
| `types.h` | Local semantic input types, owning key and boundary values, directions and decoded parts |
| `errors.h` | Input errors, malformed-key reasons and typed positions |
| `detail/format.h` | Private tags, checked length helpers, byte inversion and primitive format rules |
| `writer.h` | Atomic append of scalar parts and tuple ownership |
| `reader.h` | Bounded canonical decoding and full validation |
| `bounds.h` | Prefix and inclusive/exclusive range conversion |
| `compare.h` | Unsigned byte comparison and prefix-length behavior |
| `compare.h` (detailed operation) | Kind-aware comparison returning ordering and stopping part position directly from canonical bytes |
| `indexed_key.h` (optional) | Owned/borrowed key-plus-boundary forms and validated reconstruction to accelerate repeated comparisons |

1. Fix independent golden vectors and the primitive semantic comparator first.
   Document kind tags and canonical rules beside those vectors.
2. Implement traits, local semantic types, checked byte arithmetic and integer
   encoding/decoding. Exercise both signs with padded/zero inputs, signed
   minima, optional 64-bit results and the short/extended-length boundary.
3. Add floats, text, booleans, null/absence, UUID and fixed-width numbers; enforce
   canonical rejection before exposing a completed key.
4. Compose tuples, descending parts and reader ownership, then the range builder.
   Add direct structural field tracking to detailed comparison. Optional cached
   boundaries require validated construction and correct ownership/lifetimes.
5. Run randomized ordering/round-trip/corruption tests and allocation-failure
   tests. Verify compare has no allocations.
6. Publish the primitive contract and vectors for engine-owned adapter tests.
   Verify unchanged bigint byte input, unified position/integer keys and the
   distinct boolean/float/text kinds without selecting deferred index forms.

No platform-selected sources are needed. Apply the workspace syntax-aware
source check to every new source/header, including uncompiled test fixtures:
braced control-flow bodies and no user-code preprocessor conditionals. Do not
make acceptance depend only on building the host target.

## Acceptance tests and requirement coverage

The member owns and runs its GoogleTest conformance suite. Use an isolated
standard-only traits binding and a bounded/failing allocation binding; neither
loads the engine, a database nor a bigint library. Run the same vectors on
macOS, Linux and Windows. The engine owner separately runs the consumer adapter
fixture when integrating the public API.

Keep vectors as portable data with explicit kind/direction, signed decimal
integer text or explicitly least-significant-first magnitude hex, text bytes
in hex, and expected encoded hex.
Floating edge vectors use exact bit patterns so decimal parsers cannot hide
rounding. The fixture loader is test-only; production headers need no parser.

Initial ascending examples are: none `10`; false `20 00`; true `20 01`;
zero integer `30 01`; integer one `30 02 01 01`; integer minus one
`30 00 FE FE`; integer 256 `30 02 02 01 00`; empty text `50 00 00`;
text `A`, zero byte, `B` is `50 41 00 FF 42 00 00`; explicit null `60`.
Descending true is `DF FE`, descending false `DF FF`. These are specified
acceptance vectors; implementation tests must verify them.

| Requirements | Design location and decisive check |
| --- | --- |
| KEY-1 | Boundary/contracts: compile a consumer with only standard headers plus this library; production dependency scan excludes every other Gyldan component; local faults are exercised. |
| KEY-2, KEY-13 | Integers/adapter: int64 and two-sign least-significant-first magnitude routes produce identical bytes across the signed range; asymmetric byte patterns pass to the encoder unchanged and return in the same byte order. |
| KEY-3 | Scalar format: repository-owned portable golden vectors and an independent part comparator that calls neither the production encoder nor database comparators. |
| KEY-10 | Tuples: unsigned-byte comparison, high-bit bytes, equal prefixes and shorter tuple first. |
| KEY-11, KEY-12 | Scalar format: randomized pairwise semantic order equals encoded order within one direction schema; equality has one representation; all kind boundaries are checked. |
| KEY-14 | Floats: both zeros give one encoding, reader rejects alternate zero, every NaN category is refused, finite extrema/subnormals/infinities order correctly. |
| KEY-15 | Text: arbitrary byte strings, zero escaping, high bytes and byte prefixes order independently of locale. |
| KEY-16 | Integers: padded most-significant ends normalize; empty and all-zero magnitudes with either sign encode as the one zero key. |
| KEY-17 | Detailed comparison: independently verify ordering and stopping part, matching-part count and equality/tuple-end outcomes; verify byte offsets/regions if exposed. |
| KEY-18 | Direct comparison works without metadata, follows kind-specific boundaries, and agrees with raw ordering. Optional cached boundaries stay outside ordered bytes and are library-constructed. |
| KEY-19 | No allocation or decoded value construction; structural parsing is permitted. Test every kind/direction, unequal lengths, empty keys and prefix endings. Any optional metadata remains valid and failed appends preserve it with the bytes. |
| KEY-20, KEY-21 | Tuples: arbitrary-length mixed-kind round trips; reader resumes at exactly the next part; empty tuple and adjacent variable-length parts work. |
| KEY-22 | Scalar format: round-trip all eight kinds; none/null end after their tag, and payload kinds refuse truncation, including exact UUID/u64 widths. |
| KEY-23 | Engine adapter: each first-build value category has its primitive payload, including present-reference UUID and explicit null; preserve the explicit NaN refusal and KEY-27 deferral. |
| KEY-24 | Descending: complement reverses each kind and cross-kind comparisons; mixed ascending/descending positions leave neighboring ordering unchanged. |
| KEY-25 | Contracts/reader: each decoded part reports the exact kind, direction and owned value, including adjacent mixed-direction variable-width parts. |
| KEY-26 | Integers: canonical two-sign least-significant-first results; zero is non-negative and empty; both signed 64-bit extrema provide the optional scalar, and one beyond each does not. |
| KEY-27 | Deferred: null-reference encoding is selected with the index owner part; first-build tests and adapters must not reserve a UUID or assert an unselected representation. |
| KEY-28 | Engine adapter: no key, integer 1, float 1.0, true and text `1` yield five distinct parts in kind order; position 1 and every integer representation of 1 yield the same part. |
| KEY-30 | Tuple/index seam: repeated indexed values with distinct UUID or number suffixes remain distinct adjacent keys, using writer APIs only. |
| KEY-31 | Bounds: randomized complete prefixes contain every matching extension and no nonmatching key, including descending next parts and the empty prefix. |
| KEY-32 | Bounds: every inclusive/exclusive endpoint combination, unbounded ends, equal/inverted ranges, descending endpoints and arbitrary trailing suffixes. |
| KEY-40 | Fault model: test every listed refusal with its exact reason in both directions, including `next` at end and the distinction between invalid NaN and noncanonical negative zero. |
| KEY-41 | Fault model: length values near the largest 64-bit value and every extent beyond the remaining input return `cut_short`, without overflow or any allocation. |
| KEY-42 | Fault model: writing each NaN category returns the separate writing reason `not_a_number` and leaves prior tuple bytes unchanged. |

Integer boundaries include 0, ±1, signed 64-bit extrema and magnitude lengths
1, 2, 253, 254, 255 and 256; test nonzero values just beyond each signed
64-bit bound. Test an advertised huge length with a short buffer to prove
bounded refusal without allocating the advertised size. Use generated
tuples for independent lexicographic comparison, and mutate valid encodings to
exercise the decoder; successful decode must re-encode to exactly the input.
Allocation failures at each append step must retain the preceding tuple.

Completion means all first-build KEY requirements have executable tests,
golden vectors are stable and independently explained, the primitive contract
is ready for the engine adapter fixture, and the production include graph
remains standard-only. Record consumer integration verification separately
until the engine owner has run it; local completion does not authorize changes
to that repository. No performance benchmark result is required or claimed by this design pass.

## Deferrals and remaining decisions

First-build choices already fixed in the requirements remain fixed: integer
and float are separate kinds; kind order is the displayed table; both UUID and
fixed-width instance suffixes are supported without selecting one for indexes.
Revisiting mixed numeric index ordering, null placement, index-owner naming
and the null-reference part (KEY-27) is deferred until index work. Any future
index representation must retain the externally required key listing order and
integer/float key distinction. Tuple reading and bounds are first-build work.

The broad value-coverage wording of KEY-23 is interpreted subject to the
explicit NaN exclusion and null-reference deferral. This leaves no unresolved
first-build requirement contradiction and does not permit lossless model
serialization to be claimed for derived keys.

Remaining local choices are exact traits, wrapper and resource-error API
spellings. Engine integration verifies the required conversion semantics; it
does not choose the primitive format. No external dependency change is
proposed, and no confirmed defect outside this member blocks the encoder.
