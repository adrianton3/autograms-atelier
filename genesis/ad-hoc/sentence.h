// Turning solutions into text
#pragma once
#include "search.h"

enum { textMax = 1500 };

// Writes the whole sentence or list, then counts its letters again from scratch. Returns 0 if any count is wrong.
// `counts` and `ones` are what the search found
int writeSolution (const Problem* problem, const uint8_t* counts, uint8_t ones, char* text);

// In how many ways the letters that appear only once can be chosen. writeSolution takes the first ones in the alphabet
uint32_t countWays (const uint8_t* counts, uint8_t ones);
