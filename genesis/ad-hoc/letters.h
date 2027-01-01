// Letters are single bytes: ASCII, and from 128 on the ones in `extras`
#pragma once
#include <stdint.h>

typedef struct {
    uint8_t countsAs;   // 0 if it is a letter of its own, otherwise the letter that it is counted as
    uint8_t columns[5]; // how it looks, in the format of font.h
} Extra;

typedef struct {
    const char* name;
    const char* alphabet;
    const char* last;             // what goes before the last letter in a sentence
    const char* const* intros;    // 0 at the end
    const char* const* numerals;  // the first one is for 1, 0 at the end
} Preset;

// made by make-presets.js
extern const Extra extras[];
extern const uint8_t extraCount;
extern const char* const extraNames[]; // in UTF-8, only on the PC
extern const Preset presets[];
extern const uint8_t presetCount;

// The letter that a character is counted as, or 0 if it is not a letter
uint8_t getLetter (char character);
