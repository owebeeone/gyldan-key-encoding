#pragma once

#include <bit>
#include <climits>
#include <cmath>
#include <limits>
#include "gyldan/key_encoding/errors.h"

namespace gyldan::key_encoding::detail {

// Private wire vocabulary. Clients use semantic kinds/signs, never wire tags.
class Format {
  public:
    struct Field {
        PartKind kind;
        Direction direction;
        std::size_t start;
        std::size_t end;
        std::size_t payload;
        std::size_t length = 0;
        Sign sign = Sign::non_negative;
        Byte mask = 0;
        bool flag = false;
        std::uint64_t word = 0;
    };

    static Byte tag(PartKind kind) noexcept {
        switch (kind) {
        case PartKind::none: {
            return none_tag;
        }
        case PartKind::boolean: {
            return boolean_tag;
        }
        case PartKind::integer: {
            return integer_tag;
        }
        case PartKind::real: {
            return real_tag;
        }
        case PartKind::text: {
            return text_tag;
        }
        case PartKind::null: {
            return null_tag;
        }
        case PartKind::uuid: {
            return uuid_tag;
        }
        case PartKind::number: {
            return number_tag;
        }
        }
        return none_tag;
    }

    template <class Bytes> static void invert(Bytes &bytes) noexcept {
        for (auto &byte : bytes) {
            byte ^= invert_mask;
        }
    }

    template <class Bytes> static void word(Bytes &out, std::uint64_t value, Byte mask = 0) {
        for (unsigned remaining = word_bytes; remaining != 0; --remaining) {
            out.push_back(
                static_cast<Byte>(static_cast<Byte>(value >> ((remaining - 1) * CHAR_BIT)) ^ mask));
        }
    }

    template <class Bytes> static void integer(Bytes &out, Sign sign, MagnitudeView magnitude) {
        while (!magnitude.empty() && magnitude.back() == 0) {
            magnitude = magnitude.first(magnitude.size() - 1);
        }
        out.push_back(integer_tag);
        if (magnitude.empty()) {
            out.push_back(zero_sign);
            return;
        }
        out.push_back(sign == Sign::negative ? negative_sign : positive_sign);
        const Byte mask = sign == Sign::negative ? invert_mask : 0;
        if (magnitude.size() < extended_length) {
            out.push_back(static_cast<Byte>(static_cast<Byte>(magnitude.size()) ^ mask));
        } else {
            out.push_back(static_cast<Byte>(extended_length ^ mask));
            word(out, static_cast<std::uint64_t>(magnitude.size()), mask);
        }
        for (auto it = magnitude.rbegin(); it != magnitude.rend(); ++it) {
            out.push_back(static_cast<Byte>(*it ^ mask));
        }
    }

    template <class Bytes> static void real(Bytes &out, double value) {
        if (std::isnan(value)) {
            throw ValueHasNoKey();
        }
        const auto bits = std::bit_cast<std::uint64_t>(value == 0 ? 0.0 : value);
        out.push_back(real_tag);
        word(out, (bits & sign_bit) != 0 ? ~bits : bits | sign_bit);
    }

    static Field scan(KeyView bytes, std::size_t start) {
        std::size_t cursor = start;
        const Byte raw_tag = get(bytes, cursor, 0);
        Byte mask = 0;
        Byte kind_tag = raw_tag;
        if (!known(kind_tag)) {
            mask = invert_mask;
            kind_tag = static_cast<Byte>(raw_tag ^ mask);
            if (!known(kind_tag)) {
                throw MalformedKey(KeyFault::unknown_kind);
            }
        }
        Field field{kind(kind_tag), mask == 0 ? Direction::ascending : Direction::descending, start,
                    cursor, cursor};
        field.mask = mask;
        switch (field.kind) {
        case PartKind::none:
        case PartKind::null: {
            break;
        }
        case PartKind::boolean: {
            const auto value = get(bytes, cursor, mask);
            if (value > 1) {
                throw MalformedKey(KeyFault::invalid_value);
            }
            field.flag = value != 0;
            break;
        }
        case PartKind::integer: {
            const auto sign = get(bytes, cursor, mask);
            if (sign > positive_sign) {
                throw MalformedKey(KeyFault::invalid_value);
            }
            if (sign == zero_sign) {
                field.payload = cursor;
                break;
            }
            field.sign = sign == negative_sign ? Sign::negative : Sign::non_negative;
            field.mask = static_cast<Byte>(mask ^ (sign == negative_sign ? invert_mask : 0));
            const auto first_length = get(bytes, cursor, field.mask);
            std::uint64_t length = first_length;
            if (first_length == extended_length) {
                length = read_word(bytes, cursor, field.mask);
            }
            // Extent is checked before narrowing, allocation or canonical-form checks.
            extent(bytes, cursor, length);
            if (length == 0) {
                throw MalformedKey(KeyFault::invalid_value);
            }
            if (first_length == extended_length && length < extended_length) {
                throw MalformedKey(KeyFault::not_canonical);
            }
            if (static_cast<Byte>(bytes[cursor] ^ field.mask) == 0) {
                throw MalformedKey(KeyFault::not_canonical);
            }
            field.payload = cursor;
            field.length = static_cast<std::size_t>(length);
            cursor += field.length;
            break;
        }
        case PartKind::real: {
            const auto encoded = read_word(bytes, cursor, mask);
            const auto bits = (encoded & sign_bit) != 0 ? encoded & ~sign_bit : ~encoded;
            field.word = bits;
            if ((bits & real_exponent) == real_exponent && (bits & real_fraction) != 0) {
                throw MalformedKey(KeyFault::invalid_value);
            }
            if (bits == sign_bit) {
                throw MalformedKey(KeyFault::not_canonical);
            }
            break;
        }
        case PartKind::text: {
            for (;;) {
                if (get(bytes, cursor, mask) != 0) {
                    continue;
                }
                const auto next = get(bytes, cursor, mask);
                if (next == 0) {
                    break;
                }
                if (next != invert_mask) {
                    throw MalformedKey(KeyFault::bad_escape);
                }
            }
            break;
        }
        case PartKind::uuid: {
            extent(bytes, cursor, uuid_bytes);
            cursor += uuid_bytes;
            break;
        }
        case PartKind::number: {
            field.word = read_word(bytes, cursor, mask);
            break;
        }
        }
        field.end = cursor;
        return field;
    }

    template <class Bytes> static void append_sentinel(Bytes &bytes) {
        bytes.push_back(invert_mask);
    }

  private:
    static_assert(CHAR_BIT == 8 && sizeof(double) == 8 && std::numeric_limits<double>::is_iec559 &&
                  std::numeric_limits<double>::digits == 53 &&
                  sizeof(std::size_t) <= sizeof(std::uint64_t));
    static constexpr Byte none_tag = 0x10, boolean_tag = 0x20, integer_tag = 0x30, real_tag = 0x40;
    static constexpr Byte text_tag = 0x50, null_tag = 0x60, uuid_tag = 0x70, number_tag = 0x80;
    static constexpr Byte negative_sign = 0, zero_sign = 1, positive_sign = 2;
    static constexpr Byte invert_mask = 0xff, extended_length = 0xff;
    static constexpr unsigned word_bytes = 8, uuid_bytes = 16;
    static constexpr std::uint64_t sign_bit = std::uint64_t{1} << 63;
    static constexpr std::uint64_t real_exponent = 0x7ff0000000000000ULL;
    static constexpr std::uint64_t real_fraction = 0x000fffffffffffffULL;

    static bool known(Byte value) noexcept {
        return value == none_tag || value == boolean_tag || value == integer_tag ||
               value == real_tag || value == text_tag || value == null_tag || value == uuid_tag ||
               value == number_tag;
    }

    static PartKind kind(Byte value) noexcept {
        switch (value) {
        case none_tag: {
            return PartKind::none;
        }
        case boolean_tag: {
            return PartKind::boolean;
        }
        case integer_tag: {
            return PartKind::integer;
        }
        case real_tag: {
            return PartKind::real;
        }
        case text_tag: {
            return PartKind::text;
        }
        case null_tag: {
            return PartKind::null;
        }
        case uuid_tag: {
            return PartKind::uuid;
        }
        case number_tag: {
            return PartKind::number;
        }
        }
        return PartKind::none;
    }

    static void extent(KeyView bytes, std::size_t cursor, std::uint64_t count) {
        if (cursor > bytes.size() || count > bytes.size() - cursor) {
            throw MalformedKey(KeyFault::cut_short);
        }
    }

    static Byte get(KeyView bytes, std::size_t &cursor, Byte mask) {
        extent(bytes, cursor, 1);
        return static_cast<Byte>(bytes[cursor++] ^ mask);
    }

    static std::uint64_t read_word(KeyView bytes, std::size_t &cursor, Byte mask) {
        extent(bytes, cursor, word_bytes);
        std::uint64_t value = 0;
        for (unsigned i = 0; i < word_bytes; ++i) {
            value = (value << CHAR_BIT) | get(bytes, cursor, mask);
        }
        return value;
    }
};

} // namespace gyldan::key_encoding::detail
