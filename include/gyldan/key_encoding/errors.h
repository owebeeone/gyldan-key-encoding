#pragma once

#include <stdexcept>
#include "gyldan/key_encoding/types.h"

namespace gyldan::key_encoding {

enum class KeyFault { unknown_kind, cut_short, invalid_value, not_canonical, bad_escape };
enum class ValueFault { not_a_number };

class MalformedKey : public std::runtime_error {
  public:
    explicit MalformedKey(KeyFault reason) : std::runtime_error(message(reason)), reason_(reason) {}

    KeyFault fault() const noexcept {
        return reason_;
    }

  private:
    static const char *message(KeyFault reason) noexcept {
        switch (reason) {
        case KeyFault::unknown_kind: {
            return "unknown key part kind";
        }
        case KeyFault::cut_short: {
            return "key part is cut short";
        }
        case KeyFault::invalid_value: {
            return "invalid key part value";
        }
        case KeyFault::not_canonical: {
            return "key part is not canonical";
        }
        case KeyFault::bad_escape: {
            return "invalid text escape";
        }
        }
        return "malformed key";
    }

    KeyFault reason_;
};

class ValueHasNoKey : public std::invalid_argument {
  public:
    ValueHasNoKey() : std::invalid_argument("NaN has no key") {}

    ValueFault fault() const noexcept {
        return ValueFault::not_a_number;
    }
};

} // namespace gyldan::key_encoding
