#pragma once

#include <algorithm>
#include <limits>
#include "gyldan/key_encoding/detail/format.h"

namespace gyldan::key_encoding {

inline void validate(KeyView bytes) {
    std::size_t position = 0;
    while (position != bytes.size()) {
        position = detail::Format::scan(bytes, position).end;
    }
}

template <class Traits = StandardTraits> class BasicKeyReader {
  public:
    explicit BasicKeyReader(KeyView bytes) noexcept : bytes_(bytes) {}

    bool at_end() const noexcept {
        return position_ == bytes_.size();
    }

    typename Traits::byte_position position() const noexcept {
        return Traits::byte_position::from_native(position_);
    }

    BasicPart<Traits> next() {
        const auto field = detail::Format::scan(bytes_, position_);
        BasicPart<Traits> result;
        result.kind = field.kind;
        result.direction = field.direction;
        switch (field.kind) {
        case PartKind::none:
        case PartKind::null: {
            break;
        }
        case PartKind::boolean: {
            result.value = field.flag;
            break;
        }
        case PartKind::real: {
            result.value = std::bit_cast<double>(field.word);
            break;
        }
        case PartKind::integer: {
            result.value = integer(field);
            break;
        }
        case PartKind::text: {
            BasicText<Traits> text;
            auto cursor = field.payload;
            while (cursor < field.end - 2) {
                const auto byte = static_cast<Byte>(bytes_[cursor++] ^ field.mask);
                text.push_back(static_cast<char>(byte));
                if (byte == 0) {
                    ++cursor; // scan already validated the escape.
                }
            }
            result.value = std::move(text);
            break;
        }
        case PartKind::uuid: {
            UuidBytes uuid{};
            for (std::size_t index = 0; index < uuid.size(); ++index) {
                uuid[index] = static_cast<Byte>(bytes_[field.payload + index] ^ field.mask);
            }
            result.value = uuid;
            break;
        }
        case PartKind::number: {
            result.value = Traits::unsigned_word::from_native(field.word);
            break;
        }
        }
        position_ = field.end;
        return result;
    }

  private:
    BasicIntegerPart<Traits> integer(const detail::Format::Field &field) const {
        BasicIntegerPart<Traits> value;
        value.sign = field.sign;
        value.magnitude.reserve(field.length);
        for (std::size_t remaining = field.length; remaining != 0; --remaining) {
            value.magnitude.push_back(
                static_cast<Byte>(bytes_[field.payload + remaining - 1] ^ field.mask));
        }
        if (field.length <= 8) {
            std::uint64_t magnitude = 0;
            for (auto it = value.magnitude.rbegin(); it != value.magnitude.rend(); ++it) {
                magnitude = (magnitude << 8) | *it;
            }
            constexpr auto maximum =
                static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max());
            if (value.sign == Sign::non_negative && magnitude <= maximum) {
                value.as_int64 =
                    Traits::signed_integer::from_native(static_cast<std::int64_t>(magnitude));
            } else if (value.sign == Sign::negative && magnitude <= maximum + 1) {
                const auto native = magnitude == maximum + 1
                                        ? std::numeric_limits<std::int64_t>::min()
                                        : -static_cast<std::int64_t>(magnitude);
                value.as_int64 = Traits::signed_integer::from_native(native);
            }
        }
        return value;
    }

    KeyView bytes_;
    std::size_t position_ = 0;
};

using KeyReader = BasicKeyReader<>;

} // namespace gyldan::key_encoding
