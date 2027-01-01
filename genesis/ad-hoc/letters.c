#include "letters.h"
#include "presets.h"

uint8_t getLetter (char character) {
    const uint8_t code = character;
    if (code >= 128) { return extras[code - 128].countsAs ? extras[code - 128].countsAs : code; }

    const uint8_t lower = code | 32;
    return lower >= 'a' && lower <= 'z' ? lower : 0;
}
