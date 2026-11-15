# gyldan-key-encoding: requirements

Status: 16 November 2026. Requirements, with proposed interfaces. A signature
marked *proposed* is a starting point for review, not a decision.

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
  so that it does not depend on any big-integer library.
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

### Parts and tuples

- **KEY-20.** An encoded key is a sequence of parts. Every part ends where
  its own bytes say, so parts can be written one after another and still
  compare as the sequence of their values.
- **KEY-21.** A tuple of several parts is a first-class form: it is written
  by this repository and read back part by part by this repository. No
  caller builds or splits one by hand.
- **KEY-22.** The parts are: no value, a boolean, an integer, a float, text,
  an explicit null, a UUID, and a fixed-width unsigned number.
- **KEY-23.** Every value a property can hold has a part, including a
  reference to an instance.
- **KEY-24.** A part can be marked descending. Its order is then reversed,
  and the parts around it are unaffected.

### Serving indexes

- **KEY-30.** An index holds many entries for one indexed value, one for each
  instance that has it. So an index key is a tuple that ends with a part
  naming the instance, and this encoding supports that directly.
- **KEY-31.** For a given leading tuple, it supplies the two bounds of every
  key that starts with it: the lowest such key, and the first key after all
  of them. An equality query and a range query are both scans between two
  such bounds.
- **KEY-32.** A bound can be made from an incomplete tuple and from one whose
  last part is a range end, inclusive or exclusive.

### Faults

- **KEY-40.** Reading bytes that are not a key in its one form is refused,
  with a named reason.

## The byte forms

Each part starts with one byte that names its kind. Kinds order by that byte.

| Part | Bytes after the kind byte |
| --- | --- |
| No value | None |
| Boolean | `00` for false, `01` for true |
| Integer | A sign byte: `00` negative, `01` zero, `02` positive. For a nonzero number, the length of its magnitude, then the magnitude, most significant byte first with no leading zero. For a negative number every byte after the sign byte is complemented, so a larger magnitude comes first |
| Float | Eight bytes, most significant first: the IEEE 754 bits with the sign bit set for a positive number and every bit complemented for a negative one |
| Text | Its bytes, with each `00` written as `00 FF`, then `00 00` |
| Explicit null | None |
| UUID | Its 16 bytes |
| Fixed-width number | Eight bytes, most significant first |

The length of an integer's magnitude is one byte from 1 to 254, or `FF`
followed by eight bytes, most significant first.

No kind byte is `FF`. That is what makes the upper bound of KEY-31 simple:
the leading tuple's bytes followed by `FF`.

## Interface (proposed)

Namespace `gyldan::key_encoding`.

```cpp
enum class Sign { negative, zero, positive };
enum class Direction { ascending, descending };

class KeyWriter {                       // builds one tuple
public:
    KeyWriter& none(Direction = Direction::ascending);
    KeyWriter& boolean(bool, Direction = Direction::ascending);
    KeyWriter& integer(std::int64_t, Direction = Direction::ascending);
    KeyWriter& integer(Sign, std::span<const std::uint8_t> magnitude_most_significant_first,
                       Direction = Direction::ascending);
    KeyWriter& real(double, Direction = Direction::ascending);          // throws for NaN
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

struct Part;                            // one decoded part: its kind and its value
class KeyReader {                       // reads a tuple back, part by part
public:
    explicit KeyReader(std::span<const std::uint8_t> bytes);
    bool at_end() const noexcept;
    Part next();                        // throws MalformedKey
};

enum class KeyFault { unknown_kind, cut_short, not_canonical, bad_escape };
class MalformedKey : public std::runtime_error {
public:
    KeyFault fault() const noexcept;
};
```

## Tests required

- **Test vectors.** A plain data file of tuples and their expected bytes, in
  this repository, which an implementation in any language can be checked
  against.
- Order: for random pairs of tuples, byte order equals the order of the
  tuples compared part by part by a rule written in the test.
- Round trip: every tuple reads back as its parts.
- Edges: integers around every length boundary; the largest and smallest
  doubles, subnormals and both zeros; text with zero bytes and text that is a
  prefix of other text.
- Bounds: every key that starts with a leading tuple lies between its two
  bounds, and no other key does.
- Descending parts, alone and between ascending ones.
- Every fault of KEY-40.

## Out of scope

- Deciding what an index contains, or when it is used.
- The tree the keys are held in:
  [gyldan-bplus-tree](../../gyldan-bplus-tree/dev-docs/REQUIREMENTS.md).

## Deferred

Not in the first build. Each is an addition that can be made later without
undoing what is built first.

- **Three questions about the byte forms are fixed at their simplest answer
  for the first build:** an integer and a float are different kinds; the
  kinds sort in the order of the table above; and nothing here decides how
  an index names an instance, since a UUID and a fixed-width number are both
  parts. They are looked at again when indexes are built. Changing any of
  them means rebuilding trees and nothing else, since encoded keys are never
  in the journal.
- **Not deferred:** tuples, reading a tuple back, and the bounds of KEY-31
  and KEY-32 are in the first build.

Decisions that go with them, to be made then:

- **Whether an integer and a float order together by value.** As written
  they are different kinds, so every integer comes before every float. A
  range query over a number property that holds both would then need two
  scans. The alternative is one numeric kind.
- **Where "no value" and an explicit null sort** among the kinds: first, or
  last.
- **Which part names the instance in an index entry** (KEY-30): its UUID, or
  a dense number the database assigns.

## Open decisions

None.
