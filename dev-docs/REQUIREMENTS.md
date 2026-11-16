# gyldan-key-encoding: requirements

Status: 16 November 2026. Requirements, with proposed interfaces. A signature
marked *proposed* is a starting point, not a decision.

## Purpose

gyldan-key-encoding turns values into bytes so that comparing the bytes gives
the order of the values. A tree that only compares bytes can then hold keys
of any kind, in order, and an index can be scanned for a value or a range.

The encoded bytes are used only as keys inside trees. They are never written
to the journal, so the encoding can change whenever the trees are rebuilt.

## Where it sits

- **Uses:** the C++ standard library only.
- **Used by:** [gyldan-engine](../../gyldan-engine/dev-docs/REQUIREMENTS.md).
  See [the repository map](../../dev-docs/repo-map.md).
- **Rules for the code:**
  [C++ coding standards](../../dev-docs/CPP_CODING_STANDARDS.md).

## Requirements

### General

- **KEY-1.** It depends on nothing but the C++ standard library. It takes
  plain values, not the value types of any other gyldan repository, and it
  reports a fault with an error of its own.
- **KEY-2.** It takes an integer of any size as a sign and magnitude bytes,
  so that it does not depend on any big-integer library. The sign is one of
  two, non-negative or negative, and the magnitude is least significant byte
  first: the form [gyldan-bigint](../../gyldan-bigint/dev-docs/REQUIREMENTS.md)
  gives (BIGINT-8), so no caller reorders bytes. An integer that is read back
  is given in the same form.
- **KEY-3.** The order is defined by this document and by test vectors kept
  in this repository. It is not defined as agreement with any other code.

### Order

- **KEY-10.** Two encoded keys are compared as unsigned bytes, with a shorter
  key that is a prefix of a longer one coming first. This is what `memcmp`
  followed by a comparison of lengths gives.
- **KEY-11.** For two values of one kind, byte order equals the order of the
  values. Two values have the same bytes exactly when they are equal.
- **KEY-12.** Values of different kinds are different keys, and order by kind
  in a fixed order of kinds.
- **KEY-13.** An integer has one form whatever its size, so the same number
  given as a 64-bit integer or as a magnitude is the same key.
- **KEY-14.** Negative zero and zero are the same float key. NaN is refused.
- **KEY-15.** Text orders by its bytes. There is no locale.
- **KEY-16.** Writing an integer from a sign and a magnitude gives the one
  form of the number, whatever zero bytes the magnitude carries at its most
  significant end. A magnitude that is empty or all zero is zero, whatever
  the sign.

- **KEY-17.** Detailed comparison returns the same less/equal/greater ordering
  as KEY-10 and the position of the tuple part that caused comparison to stop.
  It reports how many complete leading parts match, identifying the last fully
  matched part when one exists. Equality and either key ending at a matching
  tuple prefix are explicit outcomes; equality has no differing part, while a
  prefix ending identifies the next part present only in the longer key. No
  absent position is represented by an ordinary position with a magic value.
  Byte mismatch offsets and per-key part regions may be additional diagnostics.
- **KEY-18.** Detailed comparison works directly from canonical tuple bytes,
  without requiring separately stored boundary metadata. The library determines
  part boundaries from each kind's format: integer lengths, fixed-size payloads
  or escaped text terminators, including descending forms. Callers do not parse
  those boundaries themselves. A boundary index may optionally accelerate
  repeated comparisons; if supplied it has one entry per part, remains outside
  ordered bytes, and is constructed/validated by the library. It must not be a
  prerequisite for using the detailed comparator or change the key's byte form.
- **KEY-19.** Detailed comparison performs no allocations or construction of
  decoded values. Reading tags, lengths and escapes to track the current part
  is permitted. Untrusted bytes require library validation under KEY-40 and
  KEY-41 before being treated as canonical keys; comparison is not a promise of
  validating an unvisited suffix. Any optional boundary metadata must match the
  supplied bytes and lifetime. Matching parts and mismatch locations work for
  every kind and direction, empty tuples, equal keys and tuple-prefix endings.
  The information supports a caller's seek/skip or zigzag search; choosing or
  executing that search is not this repository's responsibility, but
  [gyldan-query](../../gyldan-query/dev-docs/REQUIREMENTS.md)'s (QRY-23).

### Parts and tuples

- **KEY-20.** An encoded key is a sequence of parts. Every part ends where
  its own bytes say, so parts can be written one after another and still
  compare as the sequence of their values.
- **KEY-21.** A tuple of several parts is a first-class form: it is written
  by this repository and read back part by part by this repository. No
  caller builds or splits one by hand.
- **KEY-22.** The parts are: no value, a boolean, an integer, a float, text,
  an explicit null, a UUID, and a fixed-width unsigned number.
- **KEY-23.** Every value the database can store has a part, including a
  reference.
- **KEY-24.** A part can be marked descending. Its order is then reversed,
  and the parts around it are unaffected.
- **KEY-25.** A part that is read back says its kind, its direction and its
  value.
- **KEY-26.** An integer that is read back is given as its sign and
  magnitude, in the one form of a number: no zero byte at the most
  significant end, and an empty magnitude for zero. It is also given as a
  64-bit integer whenever it fits, the most negative 64-bit integer included.
- **KEY-27.** *Later.* A reference with no target is a value of its own. Its
  key differs from the key of an explicit null and from the key of every
  reference that has a target. Which part it takes is settled with the part
  that names an owner in an index entry (KEY-30; see Deferred).
- **KEY-28.** Every key the database accepts has a part. No key is the
  part for no value; a position and an integer of any size are the integer
  part; text, a boolean and a float each have their own. So keys of different
  kinds are different keys (KEY-12): the integer 1, the float 1.0, the
  boolean true and the text `1` are four, and a position and an integer that
  hold the same number are one (KEY-13).

### Serving indexes

- **KEY-30.** An index holds many entries for one indexed value, one for each
  owner of that value. So an index key is a tuple that ends with a part
  naming the owner, and this encoding supports that directly.
- **KEY-31.** For a given leading tuple, it supplies the two bounds of every
  key that starts with it: the lowest such key, and the first key after all
  of them. An equality query and a range query are both scans between two
  such bounds.
- **KEY-32.** A bound can be made from an incomplete tuple and from one whose
  last part is a range end, inclusive or exclusive.

### Faults

- **KEY-40.** Reading bytes that are not a key in its one form is refused,
  with a named reason. The refusals, each with its reason, are:
  - an unknown kind: a kind byte that names no part of either direction;
  - cut short: the bytes end before the part does, or a part is read where no
    bytes remain;
  - an invalid value: a boolean that is neither false nor true; a sign byte
    that is none of the three; a nonzero integer with no magnitude; float
    bits that are NaN;
  - not in its one form: a magnitude with a leading zero byte; a length in
    the long form that fits the short form; float bits that are negative
    zero;
  - a bad escape: a zero byte in text that is neither escaped nor the end.

  A descending part is refused for the same things.
- **KEY-41.** A length that says more bytes follow than there are is refused
  as cut short whatever its size, with no overflow and before any memory is
  taken for it.
- **KEY-42.** Writing a value that has no key, which is NaN, is refused with
  an error of this repository and a named reason of its own. It is not one of
  the reasons of reading.

## The byte forms

Each part starts with one byte that names its kind. Kinds order by that byte.
All bytes below are in hexadecimal.

| Part | Kind byte | Bytes after the kind byte |
| --- | --- | --- |
| No value | `10` | None |
| Boolean | `20` | `00` for false, `01` for true |
| Integer | `30` | A sign byte: `00` negative, `01` zero, `02` positive. For a nonzero number, the length of its magnitude, then the magnitude, most significant byte first with no leading zero. For a negative number every byte after the sign byte is complemented, so a larger magnitude comes first |
| Float | `40` | Eight bytes, most significant first: the IEEE 754 bits with the sign bit set for a positive number and every bit complemented for a negative one. Negative zero is written as zero |
| Text | `50` | Its bytes, with each `00` written as `00 FF`, then `00 00` |
| Explicit null | `60` | None |
| UUID | `70` | Its 16 bytes |
| Fixed-width number | `80` | Eight bytes, most significant first |

The kind bytes are spaced so that a kind can be added between two others.

The length of an integer's magnitude is one byte from 1 to 254, or `FF`
followed by eight bytes, most significant first. Inside a key the magnitude
is most significant byte first, whatever order it was given in (KEY-2).

A descending part (KEY-24) is the ascending part with every one of its bytes
complemented, the kind byte included. Its kind byte is therefore `EF` for no
value, `DF`, `CF`, `BF`, `AF`, `9F`, `8F`, and `7F` for a fixed-width number.
No descending kind byte is an ascending one, which is how a reader tells the
direction of a part. Because no part is a prefix of another part, the
complemented parts sort in exactly the reverse order.

No kind byte of either direction is `00` or `FF`, so no part starts with
`FF`. That is what makes the upper bound of KEY-31 simple: the leading
tuple's bytes followed by `FF`.

## Interface (proposed)

Namespace `gyldan::key_encoding`.

```cpp
enum class Sign { non_negative, negative };     // the two signs of KEY-2; zero is non-negative
enum class Direction { ascending, descending };

class KeyWriter {                       // builds one tuple
public:
    KeyWriter& none(Direction = Direction::ascending);
    KeyWriter& boolean(bool, Direction = Direction::ascending);
    KeyWriter& integer(std::int64_t, Direction = Direction::ascending);
    KeyWriter& integer(Sign, std::span<const std::uint8_t> magnitude_least_significant_first,
                       Direction = Direction::ascending);               // KEY-16
    KeyWriter& real(double, Direction = Direction::ascending);          // throws ValueHasNoKey for NaN
    KeyWriter& text(std::string_view, Direction = Direction::ascending);
    KeyWriter& null(Direction = Direction::ascending);
    KeyWriter& uuid(std::span<const std::uint8_t, 16>, Direction = Direction::ascending);
    KeyWriter& number(std::uint64_t, Direction = Direction::ascending);

    std::span<const std::uint8_t> bytes() const noexcept;
    std::vector<std::uint8_t> take();
};

// The first key after every key that starts with `leading` (KEY-31).
std::vector<std::uint8_t> end_of_prefix(std::span<const std::uint8_t> leading);

std::strong_ordering compare(std::span<const std::uint8_t>, std::span<const std::uint8_t>) noexcept;

// KEY-17 through KEY-19 additionally require detailed comparison with the
// stopping part position. Exact API spellings remain proposed in DESIGN.md; byte and part
// positions use library-local semantic types under the C++ coding standards.

enum class PartKind { none, boolean, integer, real, text, null, uuid, number };

struct IntegerPart {                    // KEY-26
    Sign sign;                                   // non_negative for zero
    std::vector<std::uint8_t> magnitude;         // least significant first; empty for zero
    std::optional<std::int64_t> as_int64;        // when the number fits
};

struct Part {                           // one decoded part (KEY-25)
    PartKind kind;
    Direction direction;
    std::variant<std::monostate,                 // none and null
                 bool, IntegerPart, double, std::string,
                 std::array<std::uint8_t, 16>,   // uuid
                 std::uint64_t> value;           // number
};

class KeyReader {                       // reads a tuple back, part by part
public:
    explicit KeyReader(std::span<const std::uint8_t> bytes);
    bool at_end() const noexcept;
    Part next();                        // throws MalformedKey
};

// Reading (KEY-40, KEY-41).
enum class KeyFault { unknown_kind, cut_short, invalid_value, not_canonical, bad_escape };
class MalformedKey : public std::runtime_error {
public:
    KeyFault fault() const noexcept;
};

// Writing (KEY-42).
enum class ValueFault { not_a_number };
class ValueHasNoKey : public std::invalid_argument {
public:
    ValueFault fault() const noexcept;
};
```

## Tests required

- **Test vectors.** A plain data file of tuples and their expected bytes, in
  this repository, which an implementation in any language can be checked
  against.
- Order: for random pairs of tuples, byte order equals the order of the
  tuples compared part by part by a rule written in the test.
- Round trip: every tuple reads back as its parts, each with its kind, its
  direction and its value.
- Edges: integers around every length boundary; the largest and smallest
  doubles, subnormals and both zeros; text with zero bytes and text that is a
  prefix of other text.
- One number, one form: the same number written as a 64-bit integer and as a
  magnitude, and as magnitudes that carry extra zero bytes, gives the same
  bytes; an empty and an all-zero magnitude give zero with either sign.
- Keys of different kinds (KEY-28): no value, the integer 1, the float 1.0,
  the boolean true and the text `1` give five different keys, in the order of
  their kinds.
- Integers read back: the smallest and largest 64-bit integers given as
  64-bit integers, the numbers one beyond each given only as a magnitude, and
  every magnitude in its one form.
- Bounds: every key that starts with a leading tuple lies between its two
  bounds, and no other key does.
- Descending parts, alone and between ascending ones.
- Every fault of KEY-40, one case for each thing it lists, checked by its
  reason, for ascending and for descending parts.
- A length close to the largest 64-bit number refused as cut short, with no
  memory taken (KEY-41).
- Writing NaN refused with its own reason (KEY-42).
- Detailed comparison: independently verify the ordering, count of complete
  matching parts and first differing part, plus byte offsets/regions if exposed. Cover every
  mismatch location, unequal field lengths, escaped text, integer-length
  boundaries, mixed directions, identical keys, empty tuples and either key
  ending at a complete matching prefix. Distinguish no matched part from a
  matched first part; a missing part has no byte region in the shorter key.
- Direct field-aware comparison requires no boundary index and agrees with raw
  byte ordering. Track field boundaries by kind rather than scanning globally
  for a delimiter; integer/fixed-width payloads may contain text terminator bytes.
- If boundary metadata is implemented, writer-produced/reconstructed indexes agree;
  one entry per part, including zero for an empty tuple. Index metadata does
  not participate in key ordering. Malformed input is refused while building
- Failed writer appends leave both the preceding tuple and any boundary index
  unchanged; ownership/mutation rules cannot leave an exposed index stale.

## Out of scope

- Deciding what an index contains, or when it is used.
- Choosing or executing query searches, including zigzag/seek-and-skip loops.
- The tree the keys are held in:
  [gyldan-bplus-tree](../../gyldan-bplus-tree/dev-docs/REQUIREMENTS.md).

## Deferred

Not in the first build. Each is an addition that can be made later without
undoing what is built first.

- **Three questions about the byte forms are fixed at their simplest answer
  for the first build:** an integer and a float are different kinds; the
  kinds sort in the order of the table above; and nothing here decides how
  an index names an owner, since a UUID and a fixed-width number are both
  parts. They are looked at again when indexes are built. Changing any of
  them means rebuilding trees and nothing else, since encoded keys are never
  in the journal, as long as the change keeps the order in which keys are
  listed to callers.
  [gyldan-core](../../gyldan-core/dev-docs/REQUIREMENTS.md) fixes that order
  (CORE-54): no key, then booleans, then integers, then floats, then text,
  which is the order of the table above.
- **Not deferred:** tuples, reading a tuple back, and the bounds of KEY-31
  and KEY-32 are in the first build.

Decisions that go with them, to be made then:

- **Whether an integer and a float order together by value.** As written
  they are different kinds, so every integer comes before every float. That
  matches the equality of stored values, in which an integer and a float
  differ. A query's condition compares numbers by value across both, so a
  range query over numbers of both kinds would then need two scans. The
  alternative is one numeric kind. It could not change the order in which
  keys are listed to callers, which has every integer before every float
  (CORE-54). Whichever is chosen, an integer and a float that hold the same
  number stay different keys, because keys of different kinds are different
  entries (KEY-12, KEY-28).
- **Where "no value" and an explicit null sort** among the kinds: first, or
  last.
- **Which part names the owner in an index entry** (KEY-30): its UUID, or
  a dense number the database assigns. The part for a reference with no
  target (KEY-27) is chosen with it.

## Open decisions

None.
