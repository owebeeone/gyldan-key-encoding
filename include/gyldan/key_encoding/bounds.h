#pragma once

#include <optional>
#include <utility>
#include "gyldan/key_encoding/compare.h"
#include "gyldan/key_encoding/reader.h"

namespace gyldan::key_encoding {

template <class Traits = StandardTraits> BasicBytes<Traits> end_of_prefix(KeyView prefix) {
    validate(prefix);
    BasicBytes<Traits> end(prefix.begin(), prefix.end());
    detail::Format::append_sentinel(end);
    return end;
}

template <class Traits = StandardTraits> struct BasicKeyRange {
    BasicBytes<Traits> lower;
    BasicBytes<Traits> upper;

    bool contains(KeyView value) const noexcept {
        return compare(value, lower) >= 0 && compare(value, upper) < 0;
    }
};

template <class Traits = StandardTraits> struct BasicRangeEnd {
    BasicBytes<Traits> part;
    Inclusion inclusion = Inclusion::inclusive;
};

// Endpoints are exactly one writer-produced part in the selected direction.
// A missing endpoint means unbounded within the given complete leading tuple.
template <class Traits = StandardTraits>
std::optional<BasicKeyRange<Traits>>
make_range(KeyView prefix, const std::optional<BasicRangeEnd<Traits>> &lower = std::nullopt,
           const std::optional<BasicRangeEnd<Traits>> &upper = std::nullopt,
           Direction direction = Direction::ascending) {
    validate(prefix);
    const auto check = [direction](const auto &end) {
        if (end) {
            const auto field = detail::Format::scan(end->part, 0);
            if (field.end != end->part.size() || field.direction != direction) {
                throw std::invalid_argument(
                    "range endpoint must be one part in the selected direction");
            }
        }
    };
    check(lower);
    check(upper);
    const auto *first = lower ? &*lower : nullptr;
    const auto *last = upper ? &*upper : nullptr;
    if (direction == Direction::descending) {
        std::swap(first, last);
    }
    BasicKeyRange<Traits> range{BasicBytes<Traits>(prefix.begin(), prefix.end()),
                                BasicBytes<Traits>(prefix.begin(), prefix.end())};
    if (first) {
        range.lower.insert(range.lower.end(), first->part.begin(), first->part.end());
        if (first->inclusion == Inclusion::exclusive) {
            detail::Format::append_sentinel(range.lower);
        }
    }
    if (last) {
        range.upper.insert(range.upper.end(), last->part.begin(), last->part.end());
        if (last->inclusion == Inclusion::inclusive) {
            detail::Format::append_sentinel(range.upper);
        }
    } else {
        detail::Format::append_sentinel(range.upper);
    }
    if (compare(range.lower, range.upper) >= 0) {
        return std::nullopt;
    }
    return range;
}

using KeyRange = BasicKeyRange<>;
using RangeEnd = BasicRangeEnd<>;

} // namespace gyldan::key_encoding
