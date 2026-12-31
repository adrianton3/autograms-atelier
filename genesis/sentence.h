// What the PC and the Genesis versions have in common: turning text to letter counts and back
#pragma once

#include <stdint.h>

typedef struct { uint32_t correction; uint8_t from, tries; } Start;

#include "tables.h"

typedef struct { const char* intro; const char* last; } Sentence;

extern const char* const numerals[NUMERAL_COUNT];
extern const Sentence sentences[];
extern const int sentenceCount;

// How many times each letter is used before any numeral is chosen, in the order in which they are searched
void countUsed (const Sentence* sentence, uint8_t used[LETTER_COUNT]);

// Writes the whole sentence, then counts its letters again from scratch. Returns 0 if it is not a pangram
// or if any count is wrong. `counts` are in the order in which letters are searched.
int writeSentence (const Sentence* sentence, const uint8_t counts[LETTER_COUNT], char* text);
