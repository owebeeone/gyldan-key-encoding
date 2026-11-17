#include <gyldan/key_encoding/key_encoding.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <bit>
#include <cmath>
#include <fstream>
#include <limits>
#include <random>
#include <sstream>
#include <string>
#include <utility>

namespace ke = gyldan::key_encoding;
using Bytes = ke::EncodedKey;
using S = ke::SignedInteger64;
using U = ke::UnsignedWord64;
gyldan::key_encoding::EncodedKey from_another_translation_unit();
void begin_allocation_probe() noexcept;
ke::ByteCount end_allocation_probe() noexcept;

namespace {

Bytes hex(const std::string &text) {
    Bytes bytes;
    if (text == "-") {
        return bytes;
    }
    if (text.size() % 2 != 0) {
        throw std::invalid_argument("odd hex fixture");
    }
    for (std::size_t p = 0; p < text.size(); p += 2) {
        bytes.push_back(static_cast<ke::Byte>(std::stoul(text.substr(p, 2), nullptr, 16)));
    }
    return bytes;
}

std::string text_bytes(const Bytes &bytes) {
    return std::string(bytes.begin(), bytes.end());
}

template <class Traits> void append_fixture(ke::BasicKeyWriter<Traits> &writer, std::string token) {
    const auto direction =
        token.front() == 'd' ? ke::Direction::descending : ke::Direction::ascending;
    token.erase(0, 2);
    const auto separator = token.find(':');
    const auto kind = token.substr(0, separator);
    const auto content = separator == std::string::npos ? "" : token.substr(separator + 1);
    if (kind == "none") {
        writer.none(direction);
    } else if (kind == "null") {
        writer.null(direction);
    } else if (kind == "bool") {
        writer.boolean(content == "1", direction);
    } else if (kind == "int") {
        writer.integer(S::from_native(std::stoll(content)), direction);
    } else if (kind == "magnitude") {
        writer.integer(content.front() == '-' ? ke::Sign::negative : ke::Sign::non_negative,
                       hex(content.substr(1)), direction);
    } else if (kind == "real") {
        writer.real(
            std::bit_cast<double>(static_cast<std::uint64_t>(std::stoull(content, nullptr, 16))),
            direction);
    } else if (kind == "text") {
        writer.text(text_bytes(hex(content)), direction);
    } else if (kind == "number") {
        writer.number(U::from_native(std::stoull(content)), direction);
    } else if (kind == "uuid") {
        const auto bytes = hex(content);
        if (bytes.size() != 16) {
            throw std::invalid_argument("UUID fixture must have 16 bytes");
        }
        ke::UuidBytes uuid{};
        std::copy(bytes.begin(), bytes.end(), uuid.begin());
        writer.uuid(uuid, direction);
    } else {
        throw std::invalid_argument("unknown vector kind");
    }
}

template <class Traits>
void append_part(ke::BasicKeyWriter<Traits> &writer, const ke::BasicPart<Traits> &part) {
    switch (part.kind) {
    case ke::PartKind::none: {
        writer.none(part.direction);
        break;
    }
    case ke::PartKind::null: {
        writer.null(part.direction);
        break;
    }
    case ke::PartKind::boolean: {
        writer.boolean(std::get<bool>(part.value), part.direction);
        break;
    }
    case ke::PartKind::integer: {
        const auto &integer = std::get<ke::BasicIntegerPart<Traits>>(part.value);
        writer.integer(integer.sign, integer.magnitude, part.direction);
        break;
    }
    case ke::PartKind::real: {
        writer.real(std::get<double>(part.value), part.direction);
        break;
    }
    case ke::PartKind::text: {
        writer.text(std::get<ke::BasicText<Traits>>(part.value), part.direction);
        break;
    }
    case ke::PartKind::uuid: {
        writer.uuid(std::get<ke::UuidBytes>(part.value), part.direction);
        break;
    }
    case ke::PartKind::number: {
        writer.number(std::get<U>(part.value), part.direction);
        break;
    }
    }
}

template <class Traits> void check_vectors() {
    std::ifstream input(KEY_VECTOR_FILE);
    ASSERT_TRUE(input);
    std::string line;
    std::size_t count = 0;
    while (std::getline(input, line)) {
        if (line.empty() || line.front() == '#') {
            continue;
        }
        std::istringstream columns(line);
        std::string name, spec, expected;
        ASSERT_TRUE(std::getline(columns, name, '\t'));
        ASSERT_TRUE(std::getline(columns, spec, '\t'));
        ASSERT_TRUE(std::getline(columns, expected));
        SCOPED_TRACE(name);
        ke::BasicKeyWriter<Traits> writer;
        if (spec != "-") {
            std::istringstream parts(spec);
            std::string part;
            while (std::getline(parts, part, '/')) {
                append_fixture(writer, part);
            }
        }
        EXPECT_EQ(Bytes(writer.bytes().begin(), writer.bytes().end()), hex(expected));
        ke::validate(writer.bytes());
        ke::BasicKeyReader<Traits> reader(writer.bytes());
        ke::BasicKeyWriter<Traits> rebuilt;
        while (!reader.at_end()) {
            append_part(rebuilt, reader.next());
        }
        EXPECT_EQ(ke::compare(writer.bytes(), rebuilt.bytes()), std::strong_ordering::equal);
        ++count;
    }
    EXPECT_GE(count, 30U);
}

TEST(Vectors, PortableExpectedBytesAndRoundTrips) {
    check_vectors<ke::StandardTraits>();
}

TEST(Integers, UnifiedWidthsNormalizationAndDecodedLimits) {
    const auto minimum = std::numeric_limits<std::int64_t>::min();
    const auto maximum = std::numeric_limits<std::int64_t>::max();
    for (const auto number : {minimum, minimum + 1, std::int64_t{-65536}, std::int64_t{-1},
                              std::int64_t{0}, std::int64_t{1}, std::int64_t{256}, maximum}) {
        auto magnitude = number < 0 ? static_cast<std::uint64_t>(-(number + 1)) + 1
                                    : static_cast<std::uint64_t>(number);
        Bytes bytes;
        while (magnitude != 0) {
            bytes.push_back(static_cast<ke::Byte>(magnitude));
            magnitude >>= 8;
        }
        ke::KeyWriter scalar, arbitrary;
        scalar.integer(S::from_native(number));
        bytes.insert(bytes.end(), 3, 0);
        arbitrary.integer(number < 0 ? ke::Sign::negative : ke::Sign::non_negative, bytes);
        EXPECT_EQ(scalar.take(), arbitrary.take());
        scalar.integer(S::from_native(number));
        ke::KeyReader reader(scalar.bytes());
        const auto part = std::get<ke::IntegerPart>(reader.next().value);
        ASSERT_TRUE(part.as_int64);
        EXPECT_EQ(part.as_int64->native(), number);
        EXPECT_EQ(part.sign, number < 0 ? ke::Sign::negative : ke::Sign::non_negative);
        EXPECT_TRUE(part.magnitude.empty() || part.magnitude.back() != 0);
    }
    for (const auto sign : {ke::Sign::negative, ke::Sign::non_negative}) {
        for (const auto &bytes : {Bytes{}, Bytes{0}, Bytes{0, 0}}) {
            ke::KeyWriter writer;
            writer.integer(sign, bytes);
            EXPECT_EQ(writer.take(), hex("3001"));
        }
    }
    for (const auto sign : {ke::Sign::negative, ke::Sign::non_negative}) {
        // One beyond either signed 64-bit bound.
        auto bytes = hex(sign == ke::Sign::negative ? "0100000000000080" : "0000000000000080");
        ke::KeyWriter writer;
        writer.integer(sign, bytes);
        ke::KeyReader reader(writer.bytes());
        const auto decoded = std::get<ke::IntegerPart>(reader.next().value);
        EXPECT_FALSE(decoded.as_int64);
        EXPECT_EQ(decoded.magnitude, bytes);
    }
}

TEST(Integers, ArbitraryMagnitudeLengthTransitionsBothDirections) {
    for (const auto direction : {ke::Direction::ascending, ke::Direction::descending}) {
        for (const auto sign : {ke::Sign::negative, ke::Sign::non_negative}) {
            Bytes previous;
            for (const std::size_t length : {1U, 2U, 253U, 254U, 255U, 256U, 600U, 4096U}) {
                Bytes magnitude(length, 0x91);
                magnitude.front() = 0x13; // Deliberately asymmetric endian fixture.
                ke::KeyWriter writer;
                writer.integer(sign, magnitude, direction);
                ke::KeyReader reader(writer.bytes());
                const auto part = reader.next();
                const auto integer = std::get<ke::IntegerPart>(part.value);
                EXPECT_EQ(part.direction, direction);
                EXPECT_EQ(integer.sign, sign);
                EXPECT_EQ(integer.magnitude, magnitude);
                EXPECT_TRUE(reader.at_end());
                if (!previous.empty()) {
                    const bool increasing =
                        (sign == ke::Sign::non_negative) == (direction == ke::Direction::ascending);
                    EXPECT_EQ(ke::compare(previous, writer.bytes()) < 0, increasing);
                }
                previous = writer.take();
            }
        }
    }
}

TEST(Floats, EdgesZerosAndWritingNaNs) {
    const double infinity = std::numeric_limits<double>::infinity();
    const std::vector<double> values{-infinity,
                                     -std::numeric_limits<double>::max(),
                                     -1.0,
                                     -std::numeric_limits<double>::min(),
                                     -std::numeric_limits<double>::denorm_min(),
                                     0,
                                     std::numeric_limits<double>::denorm_min(),
                                     std::numeric_limits<double>::min(),
                                     1,
                                     std::numeric_limits<double>::max(),
                                     infinity};
    Bytes previous;
    for (const auto number : values) {
        ke::KeyWriter writer;
        writer.real(number);
        if (!previous.empty()) {
            EXPECT_TRUE(ke::compare(previous, writer.bytes()) < 0);
        }
        ke::KeyReader reader(writer.bytes());
        EXPECT_EQ(std::get<double>(reader.next().value), number);
        previous = writer.take();
    }
    ke::KeyWriter plus, minus;
    plus.real(0.0);
    minus.real(-0.0);
    EXPECT_EQ(plus.take(), minus.take());
    for (const std::uint64_t bits : {0x7ff8000000000001ULL, 0xfff8000000000001ULL,
                                     0x7ff0000000000001ULL, 0xfff0000000000001ULL}) {
        ke::KeyWriter writer;
        writer.text("retained");
        const Bytes before(writer.bytes().begin(), writer.bytes().end());
        try {
            writer.real(std::bit_cast<double>(bits));
            FAIL() << "NaN accepted";
        } catch (const ke::ValueHasNoKey &error) {
            EXPECT_EQ(error.fault(), ke::ValueFault::not_a_number);
        }
        EXPECT_EQ(Bytes(writer.bytes().begin(), writer.bytes().end()), before);
    }
}

TEST(Comparison, ReportsFieldAndPrefixEndWithoutConfusingPayloadZeros) {
    for (const auto direction : {ke::Direction::ascending, ke::Direction::descending}) {
        ke::KeyWriter a, b;
        a.integer(ke::Sign::non_negative, hex("000001")).text("foo", direction).boolean(true);
        b.integer(ke::Sign::non_negative, hex("000001")).text("fooex", direction).boolean(false);
        const auto result = ke::compare_parts(a.bytes(), b.bytes());
        EXPECT_EQ(result.ordering, ke::compare(a.bytes(), b.bytes()));
        EXPECT_EQ(result.stop, ke::ComparisonStop::different_part);
        ASSERT_TRUE(result.part);
        EXPECT_EQ(result.part->native(), 1U);
        EXPECT_EQ(result.matched_parts.native(), 1U);
        ASSERT_TRUE(result.last_matched_part());
        EXPECT_EQ(result.last_matched_part()->native(), 0U);
        a = ke::KeyWriter{};
        b = ke::KeyWriter{};
        a.text(std::string("a\0\0b", 4))
            .uuid(ke::UuidBytes{})
            .integer(S::from_native(-10), direction);
        b.text(std::string("a\0\0b", 4))
            .uuid(ke::UuidBytes{})
            .integer(S::from_native(-20), direction);
        const auto numeric = ke::compare_parts(a.bytes(), b.bytes());
        EXPECT_EQ(numeric.part->native(), 2U);
        EXPECT_EQ(numeric.matched_parts.native(), 2U);
    }
    ke::KeyWriter prefix, full;
    prefix.text("prefix");
    full.text("prefix").none();
    auto result = ke::compare_parts(prefix.bytes(), full.bytes());
    EXPECT_EQ(result.stop, ke::ComparisonStop::left_ended);
    EXPECT_EQ(result.part->native(), 1U);
    EXPECT_EQ(ke::compare_parts(full.bytes(), prefix.bytes()).stop,
              ke::ComparisonStop::right_ended);
    result = ke::compare_parts({}, full.bytes());
    EXPECT_EQ(result.part->native(), 0U);
    EXPECT_FALSE(result.last_matched_part());
    result = ke::compare_parts({}, {});
    EXPECT_EQ(result.stop, ke::ComparisonStop::equal);
    EXPECT_FALSE(result.part);
    result = ke::compare_parts(full.bytes(), full.bytes());
    EXPECT_EQ(result.matched_parts.native(), 2U);
    EXPECT_FALSE(result.part);
    EXPECT_EQ(ke::compare({}, full.bytes()), std::strong_ordering::less);
}

struct SemanticInteger {
    ke::Sign sign;
    Bytes magnitude;
};

struct Sample {
    ke::PartKind kind;
    std::variant<std::monostate, bool, SemanticInteger, double, std::string, ke::UuidBytes,
                 std::uint64_t>
        value;
};

template <class Value> std::strong_ordering natural(const Value &a, const Value &b) {
    return a < b   ? std::strong_ordering::less
           : b < a ? std::strong_ordering::greater
                   : std::strong_ordering::equal;
}

// Semantic oracle: no call to the codec, decoder, raw key comparator or another Gyldan repo.
std::strong_ordering semantic(const Sample &a, const Sample &b) {
    if (a.kind != b.kind) {
        return natural(a.kind, b.kind);
    }
    switch (a.kind) {
    case ke::PartKind::none:
    case ke::PartKind::null: {
        return std::strong_ordering::equal;
    }
    case ke::PartKind::boolean: {
        return natural(std::get<bool>(a.value), std::get<bool>(b.value));
    }
    case ke::PartKind::real: {
        return natural(std::get<double>(a.value), std::get<double>(b.value));
    }
    case ke::PartKind::number: {
        return natural(std::get<std::uint64_t>(a.value), std::get<std::uint64_t>(b.value));
    }
    case ke::PartKind::uuid: {
        return natural(std::get<ke::UuidBytes>(a.value), std::get<ke::UuidBytes>(b.value));
    }
    case ke::PartKind::text: {
        const auto &x = std::get<std::string>(a.value);
        const auto &y = std::get<std::string>(b.value);
        const auto less = [](const auto &l, const auto &r) {
            return std::lexicographical_compare(
                l.begin(), l.end(), r.begin(), r.end(), [](char c, char d) {
                    return static_cast<unsigned char>(c) < static_cast<unsigned char>(d);
                });
        };
        return less(x, y)   ? std::strong_ordering::less
               : less(y, x) ? std::strong_ordering::greater
                            : std::strong_ordering::equal;
    }
    case ke::PartKind::integer: {
        const auto &x = std::get<SemanticInteger>(a.value);
        const auto &y = std::get<SemanticInteger>(b.value);
        if (x.sign != y.sign) {
            return x.sign == ke::Sign::negative ? std::strong_ordering::less
                                                : std::strong_ordering::greater;
        }
        auto order = natural(x.magnitude.size(), y.magnitude.size());
        if (order == 0) {
            for (std::size_t i = x.magnitude.size(); i != 0 && order == 0; --i) {
                order = natural(x.magnitude[i - 1], y.magnitude[i - 1]);
            }
        }
        return x.sign == ke::Sign::negative ? 0 <=> order : order;
    }
    }
    return std::strong_ordering::equal;
}

Sample random_sample(std::mt19937_64 &random) {
    const auto kind = static_cast<ke::PartKind>(random() % 8);
    switch (kind) {
    case ke::PartKind::none:
    case ke::PartKind::null: {
        return {kind, std::monostate{}};
    }
    case ke::PartKind::boolean: {
        return {kind, (random() & 1) != 0};
    }
    case ke::PartKind::integer: {
        Bytes bytes(static_cast<std::size_t>(random() % 35));
        for (auto &byte : bytes) {
            byte = static_cast<ke::Byte>(random());
        }
        if (!bytes.empty()) {
            bytes.back() = static_cast<ke::Byte>(bytes.back() | 1);
        }
        return {kind,
                SemanticInteger{!bytes.empty() && (random() & 1) != 0 ? ke::Sign::negative
                                                                      : ke::Sign::non_negative,
                                bytes}};
    }
    case ke::PartKind::real: {
        double value = 0;
        do {
            value = std::bit_cast<double>(random());
        } while (std::isnan(value));
        return {kind, value};
    }
    case ke::PartKind::text: {
        std::string text(static_cast<std::size_t>(random() % 40), '\0');
        for (auto &c : text) {
            c = static_cast<char>(random() % 3 == 0 ? 0 : random() % 256);
        }
        return {kind, text};
    }
    case ke::PartKind::uuid: {
        ke::UuidBytes uuid{};
        for (auto &byte : uuid) {
            byte = static_cast<ke::Byte>(random());
        }
        return {kind, uuid};
    }
    case ke::PartKind::number: {
        return {kind, random()};
    }
    }
    throw std::logic_error("unreachable");
}

void append_sample(ke::KeyWriter &writer, const Sample &sample, ke::Direction direction) {
    switch (sample.kind) {
    case ke::PartKind::none: {
        writer.none(direction);
        break;
    }
    case ke::PartKind::null: {
        writer.null(direction);
        break;
    }
    case ke::PartKind::boolean: {
        writer.boolean(std::get<bool>(sample.value), direction);
        break;
    }
    case ke::PartKind::integer: {
        const auto &integer = std::get<SemanticInteger>(sample.value);
        writer.integer(integer.sign, integer.magnitude, direction);
        break;
    }
    case ke::PartKind::real: {
        writer.real(std::get<double>(sample.value), direction);
        break;
    }
    case ke::PartKind::text: {
        writer.text(std::get<std::string>(sample.value), direction);
        break;
    }
    case ke::PartKind::uuid: {
        writer.uuid(std::get<ke::UuidBytes>(sample.value), direction);
        break;
    }
    case ke::PartKind::number: {
        writer.number(U::from_native(std::get<std::uint64_t>(sample.value)), direction);
        break;
    }
    }
}

TEST(Properties, MixedTuplesAgainstIndependentSemanticOracle) {
    std::mt19937_64 random(20261116);
    for (unsigned trial = 0; trial < 30000; ++trial) {
        ke::KeyWriter left, right;
        std::vector<Sample> a, b;
        const auto length_a = random() % 5, length_b = random() % 5;
        for (std::uint64_t i = 0; i < length_a; ++i) {
            a.push_back(random_sample(random));
        }
        for (std::uint64_t i = 0; i < length_b; ++i) {
            b.push_back(i < a.size() && random() % 3 != 0 ? a[static_cast<std::size_t>(i)]
                                                          : random_sample(random));
        }
        auto expected = std::strong_ordering::equal;
        std::size_t matched = 0;
        for (std::size_t i = 0; i < std::min(a.size(), b.size()); ++i) {
            auto order = semantic(a[i], b[i]);
            if (i % 2 != 0) {
                order = 0 <=> order;
            }
            if (order != 0) {
                expected = order;
                break;
            }
            ++matched;
        }
        if (expected == 0) {
            expected = a.size() <=> b.size();
        }
        for (std::size_t i = 0; i < a.size(); ++i) {
            append_sample(left, a[i],
                          i % 2 == 0 ? ke::Direction::ascending : ke::Direction::descending);
        }
        for (std::size_t i = 0; i < b.size(); ++i) {
            append_sample(right, b[i],
                          i % 2 == 0 ? ke::Direction::ascending : ke::Direction::descending);
        }
        ASSERT_EQ(ke::compare(left.bytes(), right.bytes()), expected) << trial;
        const auto detail = ke::compare_parts(left.bytes(), right.bytes());
        ASSERT_EQ(detail.ordering, expected) << trial;
        ASSERT_EQ(detail.matched_parts.native(), matched) << trial;
        ASSERT_EQ(detail.part.has_value(), expected != 0);
        if (detail.part) {
            ASSERT_EQ(detail.part->native(), matched);
        }
        ke::KeyReader reader(left.bytes());
        ke::KeyWriter rebuilt;
        while (!reader.at_end()) {
            append_part(rebuilt, reader.next());
        }
        ASSERT_EQ(ke::compare(rebuilt.bytes(), left.bytes()), std::strong_ordering::equal);
    }
}

TEST(Faults, EveryNamedReasonInBothDirections) {
    const std::vector<std::pair<std::string, ke::KeyFault>> cases{
        {"11", ke::KeyFault::unknown_kind},
        {"FF", ke::KeyFault::unknown_kind},
        {"20", ke::KeyFault::cut_short},
        {"2002", ke::KeyFault::invalid_value},
        {"3003", ke::KeyFault::invalid_value},
        {"300200", ke::KeyFault::invalid_value},
        {"3002020005", ke::KeyFault::not_canonical},
        {"300002FFFA", ke::KeyFault::cut_short},
        {"3000FDFFFA", ke::KeyFault::not_canonical},
        {"3002FF000000000000000101", ke::KeyFault::not_canonical},
        {"3002FF0000000000000001", ke::KeyFault::cut_short},
        {"3002FFFFFFFFFFFFFFFFFF", ke::KeyFault::cut_short},
        {"40FFF8000000000000", ke::KeyFault::invalid_value},
        {"407FFFFFFFFFFFFFFF", ke::KeyFault::not_canonical},
        {"4080", ke::KeyFault::cut_short},
        {"5061", ke::KeyFault::cut_short},
        {"50610001", ke::KeyFault::bad_escape},
        {"506100", ke::KeyFault::cut_short},
        {"700000", ke::KeyFault::cut_short},
        {"8000", ke::KeyFault::cut_short}};
    for (const auto &[encoded, reason] : cases) {
        for (const auto direction : {ke::Direction::ascending, ke::Direction::descending}) {
            auto bytes = hex(encoded);
            if (direction == ke::Direction::descending) {
                for (auto &byte : bytes) {
                    byte ^= 0xff;
                }
            }
            SCOPED_TRACE(encoded);
            ke::KeyReader reader(bytes);
            try {
                static_cast<void>(reader.next());
                FAIL() << "malformed bytes accepted";
            } catch (const ke::MalformedKey &error) {
                EXPECT_EQ(error.fault(), reason);
            }
            EXPECT_EQ(reader.position().native(), 0U);
        }
    }
    ke::KeyReader empty({});
    EXPECT_THROW(static_cast<void>(empty.next()), ke::MalformedKey);
    EXPECT_NO_THROW(ke::validate({}));
    EXPECT_THROW(ke::validate(hex("1011")), ke::MalformedKey);
}

TEST(Bounds, PrefixesEmptyKeysAndOwnerSuffixes) {
    ke::KeyWriter prefix;
    prefix.text("value").integer(S::from_native(5));
    const auto end = ke::end_of_prefix(prefix.bytes());
    for (std::uint64_t owner = 0; owner < 100; ++owner) {
        ke::KeyWriter full;
        full.text("value").integer(S::from_native(5)).number(U::from_native(owner));
        EXPECT_TRUE(ke::compare(full.bytes(), prefix.bytes()) >= 0);
        EXPECT_TRUE(ke::compare(full.bytes(), end) < 0);
        const auto previous = full.take();
        full.text("value").integer(S::from_native(5)).number(U::from_native(owner + 1));
        EXPECT_TRUE(ke::compare(previous, full.bytes()) < 0);
    }
    ke::KeyWriter other;
    other.text("value").integer(S::from_native(6));
    EXPECT_TRUE(ke::compare(other.bytes(), end) >= 0);
    EXPECT_EQ(ke::end_of_prefix({}), hex("FF"));
    EXPECT_THROW(ke::end_of_prefix(hex("5061")), ke::MalformedKey);
}

TEST(Bounds, AllEndpointInclusionsDirectionsAndUnboundedEnds) {
    for (const auto direction : {ke::Direction::ascending, ke::Direction::descending}) {
        for (const auto low_inclusion : {ke::Inclusion::inclusive, ke::Inclusion::exclusive}) {
            for (const auto high_inclusion : {ke::Inclusion::inclusive, ke::Inclusion::exclusive}) {
                for (int lower = -2; lower <= 2; ++lower) {
                    for (int upper = -2; upper <= 2; ++upper) {
                        for (int missing = 0; missing < 4; ++missing) {
                            ke::KeyWriter prefix, low, high;
                            prefix.text(std::string("p\0", 2));
                            low.integer(S::from_native(lower), direction);
                            high.integer(S::from_native(upper), direction);
                            const std::optional<ke::RangeEnd> l =
                                (missing & 1) != 0
                                    ? std::nullopt
                                    : std::optional<ke::RangeEnd>{{low.take(), low_inclusion}};
                            const std::optional<ke::RangeEnd> h =
                                (missing & 2) != 0
                                    ? std::nullopt
                                    : std::optional<ke::RangeEnd>{{high.take(), high_inclusion}};
                            const auto range = ke::make_range(prefix.bytes(), l, h, direction);
                            for (int value = -4; value <= 4; ++value) {
                                const bool expected =
                                    (!l || value > lower ||
                                     (value == lower &&
                                      low_inclusion == ke::Inclusion::inclusive)) &&
                                    (!h || value < upper ||
                                     (value == upper &&
                                      high_inclusion == ke::Inclusion::inclusive));
                                ke::KeyWriter candidate;
                                candidate.text(std::string("p\0", 2))
                                    .integer(S::from_native(value), direction)
                                    .none()
                                    .text("owner");
                                EXPECT_EQ(range && range->contains(candidate.bytes()), expected);
                            }
                        }
                    }
                }
            }
        }
    }
    EXPECT_THROW(
        ke::make_range({}, std::optional<ke::RangeEnd>{{hex("1010"), ke::Inclusion::inclusive}}),
        std::invalid_argument);
    EXPECT_THROW(
        ke::make_range({}, std::optional<ke::RangeEnd>{{hex("EF"), ke::Inclusion::inclusive}}),
        std::invalid_argument);
}

struct AllocationBudget {
    static inline std::ptrdiff_t remaining = -1;
    static inline std::size_t allocations = 0;
};

template <class T> struct BudgetAllocator {
    using value_type = T;
    using is_always_equal = std::true_type;
    using propagate_on_container_move_assignment = std::true_type;
    BudgetAllocator() noexcept = default;

    template <class Other> BudgetAllocator(const BudgetAllocator<Other> &) noexcept {}

    T *allocate(std::size_t count) {
        ++AllocationBudget::allocations;
        // Debug STL containers may allocate a rebound iterator proxy even in
        // noexcept constructors. Inject element-storage faults, not STL bookkeeping.
        if constexpr (std::is_same_v<T, ke::Byte> || std::is_same_v<T, char>) {
            if (AllocationBudget::remaining == 0) {
                throw std::bad_alloc();
            }
            if (AllocationBudget::remaining > 0) {
                --AllocationBudget::remaining;
            }
        }
        return std::allocator<T>{}.allocate(count);
    }

    void deallocate(T *pointer, std::size_t count) noexcept {
        std::allocator<T>{}.deallocate(pointer, count);
    }

    template <class Other> bool operator==(const BudgetAllocator<Other> &) const noexcept {
        return true;
    }
};

struct BudgetTraits : ke::StandardTraits {
    template <class T> using allocator = BudgetAllocator<T>;
};

TEST(Vectors, PortableVectorsAndRoundTripsWithAlternateBinding) {
    AllocationBudget::remaining = -1;
    check_vectors<BudgetTraits>();
}

TEST(Resources, FailedAppendsAndReadsRetainStateAcrossAlternateBinding) {
    bool succeeded = false;
    const std::string text(300, '\0');
    for (std::ptrdiff_t budget = 0; budget < 40; ++budget) {
        AllocationBudget::remaining = -1;
        ke::BasicKeyWriter<BudgetTraits> writer;
        writer.integer(S::from_native(7));
        const Bytes before(writer.bytes().begin(), writer.bytes().end());
        AllocationBudget::remaining = budget;
        try {
            writer.text(text);
            succeeded = true;
        } catch (const std::bad_alloc &) {
            AllocationBudget::remaining = -1;
            EXPECT_EQ(Bytes(writer.bytes().begin(), writer.bytes().end()), before);
        }
        AllocationBudget::remaining = -1;
        if (succeeded) {
            ke::BasicKeyReader<BudgetTraits> reader(writer.bytes());
            EXPECT_EQ(std::get<ke::BasicIntegerPart<BudgetTraits>>(reader.next().value)
                          .as_int64->native(),
                      7);
            const auto before_read = reader.position();
            AllocationBudget::remaining = 0;
            EXPECT_THROW(static_cast<void>(reader.next()), std::bad_alloc);
            AllocationBudget::remaining = -1;
            EXPECT_EQ(reader.position(), before_read);
            EXPECT_EQ(std::get<ke::BasicText<BudgetTraits>>(reader.next().value).size(),
                      text.size());
            break;
        }
    }
    AllocationBudget::remaining = -1;
    EXPECT_TRUE(succeeded);
}

TEST(Resources, HugeLengthsRefuseWithoutMagnitudeAllocationAndComparisonAllocatesNothing) {
    const auto damaged = hex("3002FFFFFFFFFFFFFFFFFF");
    ke::BasicKeyReader<BudgetTraits> reader(damaged);
    AllocationBudget::remaining = 0;
    AllocationBudget::allocations = 0;
    try {
        static_cast<void>(reader.next());
        FAIL();
    } catch (const ke::MalformedKey &error) {
        EXPECT_EQ(error.fault(), ke::KeyFault::cut_short);
    }
    EXPECT_EQ(AllocationBudget::allocations, 0U);
    const auto a = hex("506100FF000030020101"), b = hex("506100FF000030020102");
    const auto compared = ke::compare_parts<BudgetTraits>(a, b);
    EXPECT_TRUE(compared.ordering < 0);
    EXPECT_EQ(compared.part->native(), 1U);
    EXPECT_EQ(AllocationBudget::allocations, 0U);
    AllocationBudget::remaining = -1;
}

TEST(Headers, IndependentTranslationUnitsLink) {
    const auto key = from_another_translation_unit();
    ke::KeyReader stable(key);
    EXPECT_EQ(std::get<std::string>(stable.next().value), "linked");
}

TEST(Resources, DirectComparisonDoesNotAllocateWithDefaultBinding) {
    ke::KeyWriter left, right;
    left.text(std::string(1000, '\0')).integer(ke::Sign::negative, Bytes(600, 0x11)).text("foo");
    right.text(std::string(1000, '\0')).integer(ke::Sign::negative, Bytes(600, 0x11)).text("fooex");
    begin_allocation_probe();
    const auto result = ke::compare_parts(left.bytes(), right.bytes());
    const auto raw = ke::compare(left.bytes(), right.bytes());
    const auto allocated = end_allocation_probe();
    EXPECT_EQ(result.ordering, raw);
    EXPECT_EQ(result.part->native(), 2U);
    EXPECT_EQ(allocated.native(), 0U);
}

} // namespace
