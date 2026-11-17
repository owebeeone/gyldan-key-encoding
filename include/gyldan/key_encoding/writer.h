#pragma once

#include <array>
#include <string_view>
#include <utility>
#include "gyldan/key_encoding/detail/format.h"

namespace gyldan::key_encoding {

template <class Traits = StandardTraits> class BasicKeyWriter {
  public:
    using bytes_type = BasicBytes<Traits>;

    KeyView bytes() const noexcept {
        return bytes_;
    }

    bytes_type take() {
        return std::exchange(bytes_, bytes_type{});
    }

    BasicKeyWriter &none(Direction direction = Direction::ascending) {
        return simple(PartKind::none, direction);
    }

    BasicKeyWriter &null(Direction direction = Direction::ascending) {
        return simple(PartKind::null, direction);
    }

    BasicKeyWriter &boolean(bool value, Direction direction = Direction::ascending) {
        bytes_type part{detail::Format::tag(PartKind::boolean), static_cast<Byte>(value)};
        return commit(part, direction);
    }

    BasicKeyWriter &integer(typename Traits::signed_integer value,
                            Direction direction = Direction::ascending) {
        const auto native = value.native();
        auto magnitude = native < 0 ? static_cast<std::uint64_t>(-(native + 1)) + 1
                                    : static_cast<std::uint64_t>(native);
        std::array<Byte, 8> bytes{};
        std::size_t length = 0;
        while (magnitude != 0) {
            bytes[length++] = static_cast<Byte>(magnitude);
            magnitude >>= 8;
        }
        return integer(native < 0 ? Sign::negative : Sign::non_negative,
                       MagnitudeView(bytes.data(), length), direction);
    }

    BasicKeyWriter &integer(Sign sign, MagnitudeView magnitude,
                            Direction direction = Direction::ascending) {
        bytes_type part;
        detail::Format::integer(part, sign, magnitude);
        return commit(part, direction);
    }

    BasicKeyWriter &real(double value, Direction direction = Direction::ascending) {
        bytes_type part;
        detail::Format::real(part, value);
        return commit(part, direction);
    }

    BasicKeyWriter &text(std::string_view value, Direction direction = Direction::ascending) {
        bytes_type part{detail::Format::tag(PartKind::text)};
        for (const char character : value) {
            const auto byte = static_cast<Byte>(character);
            part.push_back(byte);
            if (byte == 0) {
                detail::Format::append_sentinel(part);
            }
        }
        part.push_back(0);
        part.push_back(0);
        return commit(part, direction);
    }

    BasicKeyWriter &uuid(const UuidBytes &value, Direction direction = Direction::ascending) {
        bytes_type part{detail::Format::tag(PartKind::uuid)};
        part.insert(part.end(), value.begin(), value.end());
        return commit(part, direction);
    }

    BasicKeyWriter &number(typename Traits::unsigned_word value,
                           Direction direction = Direction::ascending) {
        bytes_type part{detail::Format::tag(PartKind::number)};
        detail::Format::word(part, value.native());
        return commit(part, direction);
    }

  private:
    BasicKeyWriter &simple(PartKind kind, Direction direction) {
        bytes_type part{detail::Format::tag(kind)};
        return commit(part, direction);
    }

    BasicKeyWriter &commit(bytes_type &part, Direction direction) {
        if (direction == Direction::descending) {
            detail::Format::invert(part);
        }
        // Bytes are nonthrowing scalar elements; vector insertion has the strong guarantee.
        bytes_.insert(bytes_.end(), part.begin(), part.end());
        return *this;
    }

    bytes_type bytes_;
};

using KeyWriter = BasicKeyWriter<>;

} // namespace gyldan::key_encoding
