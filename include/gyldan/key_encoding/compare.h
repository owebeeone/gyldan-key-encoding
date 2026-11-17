#pragma once

#include <algorithm>
#include <cstring>
#include "gyldan/key_encoding/detail/format.h"

namespace gyldan::key_encoding {

// Also compares scan sentinels and non-key byte spans. No validation or allocation.
inline std::strong_ordering compare(KeyView left, KeyView right) noexcept {
    const auto common = std::min(left.size(), right.size());
    if (common != 0) {
        const auto order = std::memcmp(left.data(), right.data(), common);
        if (order != 0) {
            return order < 0 ? std::strong_ordering::less : std::strong_ordering::greater;
        }
    }
    return left.size() <=> right.size();
}

// Inputs must be canonical tuples; validate external bytes once before reuse.
// Only structural fields are inspected. No decoded strings/magnitudes are constructed.
template <class Traits = StandardTraits>
BasicKeyComparison<Traits> compare_parts(KeyView left, KeyView right) {
    std::size_t a = 0, b = 0, matched = 0;
    while (a != left.size() && b != right.size()) {
        const auto field_a = detail::Format::scan(left, a);
        const auto field_b = detail::Format::scan(right, b);
        const auto order =
            compare(left.subspan(a, field_a.end - a), right.subspan(b, field_b.end - b));
        if (order != 0) {
            return {order, ComparisonStop::different_part, Traits::part_count::from_native(matched),
                    Traits::part_position::from_native(matched)};
        }
        a = field_a.end;
        b = field_b.end;
        ++matched;
    }
    if (a == left.size() && b == right.size()) {
        return {std::strong_ordering::equal, ComparisonStop::equal,
                Traits::part_count::from_native(matched), std::nullopt};
    }
    const bool left_ended = a == left.size();
    return {left_ended ? std::strong_ordering::less : std::strong_ordering::greater,
            left_ended ? ComparisonStop::left_ended : ComparisonStop::right_ended,
            Traits::part_count::from_native(matched), Traits::part_position::from_native(matched)};
}

} // namespace gyldan::key_encoding
