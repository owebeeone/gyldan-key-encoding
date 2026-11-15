# gyldan-key-encoding design

Status: 16 November 2026. Implementation design for the first build. Requirement
semantics come from [REQUIREMENTS.md](REQUIREMENTS.md); API names, tag values,
module layout and adapter conventions below are design proposals. No code or
runtime validation is claimed by this document.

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
| `Sign` / `Direction` | Named negative/zero/positive and ascending/descending states. |
| `SignedInteger64`, `UnsignedWord64` | Library-local semantic scalar wrappers at the integer API boundary. |
| `MagnitudeView` | Borrowed most-significant-first magnitude, consumed during the append call; sign is a separate named input. |
| `UuidBytes` | Exactly 16 uninterpreted bytes, with no dependency on the database UUID class. |
| `ByteCount`, `BytePosition` | Local named quantities for checked length arithmetic, reader position and diagnostic position. |
| `KeyRange`, `ScanBoundary` | An owned half-open byte interval, or a named empty range. Bounds are not keys and need not decode as tuples. |

The raw integer signatures in the requirements are marked proposed. The design
uses local semantic wrappers to respect the stated
[C++ interface rules](../../dev-docs/CPP_CODING_STANDARDS.md), without adding a
base dependency. Explicit conversion from host scalar/byte types is confined to
these boundary types, not spread through the encoder or engine call sites.
The exact wrapper construction spelling is an implementation handshake.

Writer inputs are checked before their new part becomes visible. A rejected
value or allocation failure leaves the writer's preceding tuple unchanged.
Implement this by encoding into an append checkpoint or temporary part and
committing the new length only after success. Reader failure leaves its cursor
at the failing part's start. `compare` compares already supplied byte sequences
without decoding, allocation or exceptions; validation is a separate operation.

An owning encoded key can cross threads as an immutable value. Independent
writers/readers share no state; simultaneous mutation of one builder is the
caller's responsibility. This is a CPU-only library with identical output on
macOS, Linux and Windows. C++ templates are header-only and collaborators such
as a test allocation policy are substitutable.

## Scalar format and canonicality

The following tag assignment is the local first-build proposal. Its order is
required; the literal bytes are format choices confined to derived tree keys.
The codec and golden vectors are the sole owners of these numbers.

| Kind | Ascending tag | Ascending payload |
| --- | --- | --- |
| No value | `10` | None |
| Boolean | `11` | `00` false, `01` true |
| Integer | `12` | Sign, optional magnitude length and magnitude, as below |
| Float | `13` | Eight transformed IEEE binary64 bytes |
| Text | `14` | Escaped bytes followed by `00 00` |
| Explicit null | `15` | None |
| UUID | `16` | Exactly 16 bytes in supplied order |
| Fixed-width unsigned number | `17` | Exactly eight bytes, most significant first |

Order within one direction is no value, boolean, integer, float, text, explicit
null, UUID, fixed-width number. Integer and float remain different kinds even
when numerically equal. A boolean is not an integer. Text is arbitrary bytes:
no locale, Unicode normalization or UTF-8 validation participates in ordering.
UUIDs are ordered by their supplied bytes, without UUID-version interpretation.
The fixed-width number is a different kind from a general integer.

Every payload has a unique end. None/null have no payload; booleans, floats,
UUIDs and fixed-width numbers have fixed payload lengths; integers carry their
length; text has an escaped terminator. No complete encoding of one part is a
proper prefix of another complete part. This property is required by both
tuple concatenation and descending encoding.

### Integers

All integer entry points use one encoder. Strip leading magnitude zeros before
encoding; all-zero magnitudes normalize to sign zero and an empty magnitude.
A zero sign with a nonzero magnitude is an invalid input. Negative input with
zero magnitude becomes canonical zero. This is input normalization, whereas
noncanonical *encoded bytes* are refused by the reader.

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

Decoding reverses the transformation and rejects NaN and the alternate
negative-zero form as noncanonical. The reader must not silently normalize
malformed bytes to a valid value, or distinct byte strings would decode as the
same key.

### Text and descending parts

Text bytes other than `00` are literal. Each `00` becomes `00 FF`; `00 00`
terminates the part. Any other byte after an escape-leading zero is a bad
escape. Reaching the end before the terminator is a truncated part.

To mark a part descending, complement its **entire ascending encoding**, tag
included. Descending tags are therefore `EF` through `E8`. The reader recognizes
that tag family, uncomplements bytes as it reads the one part, and returns the
decoded value with `Direction::descending`. No part tag is `FF` in either
direction. No delimiter outside the complemented part is needed.

Because part encodings are prefix-free, complementing every byte reverses the
comparison for that part, including its kind order. It does not reverse tuple
length order or the order of neighboring parts. Keys in one ordered table must
share the direction chosen for each tuple position; mixing schemas is a caller
error. The encoder can read a mixed-direction tuple without knowing its schema.
Equality and order tests compare tuples under the same direction schema.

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
semantic model-to-primitive mapping, not byte construction. The first slot
table uses `(instance number, property number, semantic key-kind, payload)`
through ordinary writer calls. The engine owns those number assignments and
the discriminator, which follows core's key order: none, position, arbitrary
integer, text, boolean, real. Its payload uses the corresponding primitive
part; none has a no-value marker, and position and arbitrary integer both use
the integer primitive. The explicit discriminator keeps position 1 distinct
from integer 1 despite their identical primitive integer payload. It is an
engine-owned derived-format tag, not a core record tag or an encoder kind tag.

[gyldan-bigint](../../gyldan-bigint/dev-docs/REQUIREMENTS.md) exports
least-significant-first magnitudes. The engine explicitly reverses that view
into most-significant-first input here and translates its two-state sign into
negative/zero/positive. This conversion is neither a new encoder dependency
nor permission to change the bigint boundary format. Integer keys normalize
across small and big integer routes; floats and booleans remain separate.

The eight primitive parts cover model value payloads, including UUID references,
but a model value can also carry a distinction that is not an encoder primitive
kind. The proposed complete *model-value tuple* convention is:

| Model value | Parts supplied by the engine |
| --- | --- |
| Missing value | No-value part, only where the engine schema permits absence |
| Text, boolean, number-integer, number-float, bigint | Fixed-width semantic-kind tag, then the corresponding primitive payload part |
| Explicit null | Its semantic-kind tag, then explicit-null part |
| Present reference | Reference semantic-kind tag, boolean true, UUID part |
| Null reference | Reference semantic-kind tag, boolean false |

The engine/core own the semantic-kind tags and any ordering among model-value
categories. Encoder kind tags remain private to this component. This adapter
preserves a null reference separately from explicit null and from a reference
to an all-zero UUID; it also preserves bigint versus number-integer value kinds
if the model distinguishes them. No nil-UUID reservation is assumed. All parts
are written and read by the encoder, including discriminator words, so clients
still do not concatenate or split bytes by hand. The vector schema must test
this adapter even before query indexes exist. Such vectors belong to the
engine integration suite; primitive codec vectors stay model-independent here.

This convention is a cross-repository design proposal, not an assertion that a
ninth primitive kind is already specified or that query indexes are now in
scope. KEY-23 is met by providing all primitive payloads and a complete tuple
composition route without loss of model distinctions. Core's value contract
distinguishes number-integer, number-float and bigint variants. The engine must
fix its semantic tags and run the adapter checks before implementing a consuming
tree. This does not
block implementation of primitive encoding.

## Fault model and resource behavior

`MalformedKey` carries a local `KeyFault` and typed byte position. Required
reasons are `unknown_kind`, `cut_short`, `not_canonical`, and `bad_escape`.
Invalid boolean values, invalid integer signs/length forms/leading zeros,
encoded NaNs and alternate zero forms are noncanonical. Unknown direction/tag
bytes, including the bound sentinel when read as a key, are unknown kinds.

Writer-side `InvalidKeyValue` carries named input reasons such as `nan` and
`inconsistent_magnitude_sign`. Checked length overflow has its own named reason;
allocation exhaustion may remain the standard allocation exception. None of
these errors imports a database error class. The engine translates errors at
its own public boundary when necessary; programmer-created malformed derived
keys are not treated as absent database values.

Reader construction stores a bounded view; `next` parses only the next part.
Full validation consumes until `at_end` and rejects any trailing malformed
bytes. Never trust a claimed integer length for allocation before verifying it
against remaining input and checked capacity arithmetic. Public results own
variable-length payloads, so decoding may allocate; byte comparison does not.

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

1. Fix independent golden vectors and the primitive semantic comparator first.
   Document kind tags and canonical rules beside those vectors.
2. Implement local types, checked byte arithmetic and integer encoding/decoding;
   exercise signed minima and the short/extended-length boundary.
3. Add floats, text, booleans, null/absence, UUID and fixed-width numbers; enforce
   canonical rejection before exposing a completed key.
4. Compose tuples, descending parts and reader ownership, then the range builder.
5. Run randomized ordering/round-trip/corruption tests and allocation-failure
   tests. Verify compare has no allocations.
6. Have the engine consume the public API in its slot-key/value adapter tests;
   compare adapter outputs across integer routes and verify all model distinctions.

No platform-selected sources are needed. Apply the workspace syntax-aware
source check to every new source/header, including uncompiled test fixtures:
braced control-flow bodies and no user-code preprocessor conditionals. Do not
make acceptance depend only on building the host target.

## Acceptance tests and requirement coverage

Keep vectors as portable data with explicit kind/direction, signed decimal
integer text or magnitude hex, text bytes in hex, and expected encoded hex.
Floating edge vectors use exact bit patterns so decimal parsers cannot hide
rounding. The fixture loader is test-only; production headers need no parser.

Initial ascending examples are: none `10`; false `11 00`; true `11 01`;
zero integer `12 01`; integer one `12 02 01 01`; integer minus one
`12 00 FE FE`; integer 256 `12 02 02 01 00`; empty text `14 00 00`;
text `A`, zero byte, `B` is `14 41 00 FF 42 00 00`; explicit null `15`.
Descending true is `EE FE`, descending false `EE FF`. These are specified
acceptance vectors; implementation tests must verify them.

| Requirements | Design location and decisive check |
| --- | --- |
| KEY-1 | Boundary/contracts: compile a consumer with only standard headers plus this library; production dependency scan excludes every other Gyldan component; local faults are exercised. |
| KEY-2, KEY-13 | Integers/adapter: int64 and sign+magnitude routes produce identical bytes across the signed range, padded magnitudes normalize, and engine reverses bigint magnitude order explicitly. |
| KEY-3 | Scalar format: repository-owned portable golden vectors and an independent part comparator that calls neither the production encoder nor database comparators. |
| KEY-10 | Tuples: unsigned-byte comparison, high-bit bytes, equal prefixes and shorter tuple first. |
| KEY-11, KEY-12 | Scalar format: randomized pairwise semantic order equals encoded order within one direction schema; equality has one representation; all kind boundaries are checked. |
| KEY-14 | Floats: both zeros give one encoding, reader rejects alternate zero, every NaN category is refused, finite extrema/subnormals/infinities order correctly. |
| KEY-15 | Text: arbitrary byte strings, zero escaping, high bytes and byte prefixes order independently of locale. |
| KEY-20, KEY-21 | Tuples: arbitrary-length mixed-kind round trips; reader resumes at exactly the next part; empty tuple and adjacent variable-length parts work. |
| KEY-22 | Scalar format: a round-trip and malformed-length case for each of the eight kinds, including exact UUID/u64 widths. |
| KEY-23 | Engine adapter: every core value form maps losslessly, including present/null references, explicit null, all-zero UUID target, int/bigint distinctions and absence. |
| KEY-24 | Descending: complement reverses each kind and cross-kind comparisons; mixed ascending/descending positions leave neighboring ordering unchanged. |
| KEY-30 | Tuple/index seam: repeated indexed values with distinct UUID or number suffixes remain distinct adjacent keys, using writer APIs only. |
| KEY-31 | Bounds: randomized complete prefixes contain every matching extension and no nonmatching key, including descending next parts and the empty prefix. |
| KEY-32 | Bounds: every inclusive/exclusive endpoint combination, unbounded ends, equal/inverted ranges, descending endpoints and arbitrary trailing suffixes. |
| KEY-40 | Fault model: every named fault, truncated fixed fields/escape/extended length, noncanonical integers/zeros/NaNs, illegal boolean values, unknown tags, and bound bytes misused as a key. |

Integer boundaries include 0, ±1, signed 64-bit extrema and magnitude lengths
1, 2, 253, 254, 255 and 256. Test an advertised huge length with a short buffer
to prove bounded refusal without allocating the advertised size. Use generated
tuples for independent lexicographic comparison, and mutate valid encodings to
exercise the decoder; successful decode must re-encode to exactly the input.
Allocation failures at each append step must retain the preceding tuple.

Completion means all first-build KEY requirements have executable tests,
golden vectors are stable and independently explained, the engine adapter
handshake is recorded, and the production include graph remains standard-only.
No performance benchmark result is required or claimed by this design pass.

## Deferrals and remaining decisions

The [shared design rationale](../../dev-docs/DESIGN_RATIONALE.md) explains the
dependency and independent-test policies. The tuple, adapter and acceptance
sections above define their complete application to this encoder.

First-build choices already fixed in the requirements remain fixed: integer
and float are separate kinds; kind order is the displayed table; both UUID and
fixed-width instance suffixes are supported without selecting one for indexes.
Revisiting mixed numeric ordering, null placement, or index-instance naming is
deferred until index work. Tuple/bounds support is not deferred.

Remaining implementation handshakes are exact local wrapper/API spellings and
the engine-owned model-value discriminator assignment. Required behavior is
specified above. No external dependency change is proposed, and no confirmed
defect outside this member blocks the primitive encoder design.
