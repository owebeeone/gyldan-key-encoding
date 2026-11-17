#include <gyldan/key_encoding/key_encoding.h>

gyldan::key_encoding::EncodedKey other();

int main() {
    gyldan::key_encoding::KeyWriter writer;
    writer.text("consumer");
    return gyldan::key_encoding::compare_parts(writer.bytes(), other()).stop ==
                   gyldan::key_encoding::ComparisonStop::equal
               ? 0
               : 1;
}
