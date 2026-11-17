#pragma once

#include <array>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <variant>
#include <vector>

namespace gyldan::key_encoding {

using Byte = std::uint8_t;
using KeyView = std::span<const Byte>;
using MagnitudeView = std::span<const Byte>; // Least significant byte first.
using UuidBytes = std::array<Byte, 16>;

// Explicit native conversions are confined to these semantic boundary types.
template <class Tag, class Native> class Quantity {
  public:
    static constexpr Quantity from_native(Native value) noexcept {
        return Quantity(value);
    }

    constexpr Native native() const noexcept {
        return value_;
    }

    friend constexpr auto operator<=>(const Quantity &, const Quantity &) noexcept = default;

  private:
    constexpr explicit Quantity(Native value) noexcept : value_(value) {}

    Native value_;
};

using SignedInteger64 = Quantity<struct SignedIntegerTag, std::int64_t>;
using UnsignedWord64 = Quantity<struct UnsignedWordTag, std::uint64_t>;
using BytePosition = Quantity<struct BytePositionTag, std::size_t>;
using ByteCount = Quantity<struct ByteCountTag, std::size_t>;
using PartPosition = Quantity<struct PartPositionTag, std::size_t>;
using PartCount = Quantity<struct PartCountTag, std::size_t>;

enum class Sign { non_negative, negative };
enum class Direction { ascending, descending };
enum class PartKind { none, boolean, integer, real, text, null, uuid, number };
enum class Inclusion { inclusive, exclusive };
enum class ComparisonStop { equal, different_part, left_ended, right_ended };

struct StandardTraits {
    using signed_integer = SignedInteger64;
    using unsigned_word = UnsignedWord64;
    using byte_position = BytePosition;
    using byte_count = ByteCount;
    using part_position = PartPosition;
    using part_count = PartCount;
    template <class T> using allocator = std::allocator<T>;
};

template <class Traits = StandardTraits>
using BasicBytes = std::vector<Byte, typename Traits::template allocator<Byte>>;
template <class Traits = StandardTraits>
using BasicText =
    std::basic_string<char, std::char_traits<char>, typename Traits::template allocator<char>>;
using EncodedKey = BasicBytes<>;

template <class Traits = StandardTraits> struct BasicIntegerPart {
    Sign sign = Sign::non_negative;
    BasicBytes<Traits> magnitude;
    std::optional<typename Traits::signed_integer> as_int64;
    friend bool operator==(const BasicIntegerPart &, const BasicIntegerPart &) = default;
};

template <class Traits = StandardTraits> struct BasicPart {
    PartKind kind = PartKind::none;
    Direction direction = Direction::ascending;
    std::variant<std::monostate, bool, BasicIntegerPart<Traits>, double, BasicText<Traits>,
                 UuidBytes, typename Traits::unsigned_word>
        value;
};

template <class Traits = StandardTraits> struct BasicKeyComparison {
    std::strong_ordering ordering;
    ComparisonStop stop;
    typename Traits::part_count matched_parts;
    // For a prefix ending, this is the next part present only in the longer key.
    std::optional<typename Traits::part_position> part;

    std::optional<typename Traits::part_position> last_matched_part() const noexcept {
        if (matched_parts.native() == 0) {
            return std::nullopt;
        }
        return Traits::part_position::from_native(matched_parts.native() - 1);
    }
};

using IntegerPart = BasicIntegerPart<>;
using Part = BasicPart<>;
using KeyComparison = BasicKeyComparison<>;

} // namespace gyldan::key_encoding
