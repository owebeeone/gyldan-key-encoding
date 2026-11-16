#include <gyldan/key_encoding/key_encoding.h>

gyldan::key_encoding::EncodedKey other() {
    gyldan::key_encoding::KeyWriter writer;
    writer.text("consumer");
    return writer.take();
}
