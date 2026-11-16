#include <gyldan/key_encoding/key_encoding.h>

gyldan::key_encoding::EncodedKey from_another_translation_unit() {
    gyldan::key_encoding::KeyWriter writer;
    writer.text("linked");
    return writer.take();
}
