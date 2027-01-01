// The same search as in by-numeral/search.cpp, read the explanation there first. It has the same places, limits and balances, but
// this one is for a 68000, which handles one letter at a time, or four if they only have to be added. So here
//
//   - counting how many letters are used comes first, with one bit for each letter. That is cheap and already rejects many numerals
//   - limits are only narrowed down twice before the next numeral is tried, doing it more often doesn't pay off
//   - letters are sorted starting with the order from the last time, which is mostly right already
//   - what a range of numerals can supply is worked out when it is needed for the first time, and then remembered. A search
//     only ever needs about 500 to 1500 different ranges
//   - the functions that take most of the time are in fast.s. The ones at the end of this file do the same in C, for the PC
//
// Counts are kept one higher than what is supplied, because of the letter in its own entry. 1 means that a letter isn't used.
#include "search.h"
#include "letters.h"
#include "fast.h"

uint8_t letterCount, placesNow, onesNow;
uint8_t letterCodes[lettersMax], otherCodes[alphabetMax], otherCount;
volatile uint8_t isStopped;
uint32_t tryCount;

uint8_t wordCount;
uint8_t supply[numeralsMax + 1][supplyStride] __attribute__((aligned(4)));
int16_t balances[numeralsMax + 1]; // the count of a numeral minus the letters it takes to write it
uint8_t orderLeast[lettersMax], orderMost[lettersMax];
uint8_t sortedLeast[lettersMax + 4], sortedMost[lettersMax + 4]; // the first one is always 255

static uint8_t numeralMax, ones;
static uint32_t supplyMasks[numeralsMax + 1]; // one bit for each letter that a numeral has
static uint8_t supplyOfText[lettersMax];
static int16_t textLength;
static uint8_t bitCounts[256];

// ---------------------------------------------------------------- ranges

// rangeMemory starts with a table that tells where each range is. The rest is filled up with ranges as they are needed; once it is
// full it starts all over
uint8_t rangeMemory[rangeMemorySize] __attribute__((aligned(4)));
int16_t rangeRows[numeralsMax + 1];
uint16_t nextRange, lastRange;
static uint16_t rangeSize, rangeTableSize;

void forgetRanges (void) {
    for (uint16_t i = 0; i < rangeTableSize; i += 2) { *(int16_t*) (rangeMemory + i) = 0; }
    nextRange = rangeTableSize;
}

static void prepareRanges (void) {
    uint16_t start = 0;
    for (uint8_t low = 2; low <= numeralMax; low++) {
        rangeRows[low] = start - 2 * low - rangeMemorySize / 2;
        start += 2 * (numeralMax - low + 1);
    }
    rangeTableSize = (start + 3) & ~3;
    rangeSize = sizeof(Range) + 8 * wordCount;
    lastRange = rangeMemorySize - (lettersMax + 3) * rangeSize;
    forgetRanges();
}

static const Range* findMade (uint8_t low, uint8_t high) {
    const int16_t index = *(int16_t*) (rangeCenter + (int16_t) (rangeRows[low] + 2 * high));
    return index ? (const Range*) (rangeCenter + index) : 0;
}

const Range* makeRange (uint8_t low, uint8_t high) {
    if (nextRange == rangeMemorySize / 2) { nextRange += rangeSize; } // would be at 0
    Range* range = (Range*) (rangeMemory + nextRange);

    // starts with the largest part that there is a range for already, mostly only a few numerals are missing
    const Range* part = 0;
    uint8_t from = low, to = low;
    for (uint8_t less = 1; less < high - low && !part; less++) {
        from = low;
        to = high - less;
        part = findMade(from, to);
        if (!part) {
            from = low + less;
            to = high;
            part = findMade(from, to);
        }
    }
    if (!part) { from = to = low; }

    uint8_t* least = range->letters;
    uint8_t* most = least + 4 * wordCount;
    for (uint8_t j = 0; j < 4 * wordCount; j++) {
        least[j] = part ? part->letters[j] : supply[low][j];
        most[j] = part ? part->letters[4 * wordCount + j] : supply[low][j];
    }
    int16_t balanceLeast = part ? part->balanceLeast : balances[low], balanceMost = part ? part->balanceMost : balances[low];

    for (uint8_t numeral = low; numeral <= high; numeral++) {
        if (numeral == from) { numeral = to; continue; }
        const uint8_t* counts = supply[numeral];
        for (uint8_t j = 0; j < letterCount; j++) {
            const uint8_t value = counts[j];
            if (value < least[j]) { least[j] = value; }
            if (value > most[j]) { most[j] = value; }
        }
        const int16_t balance = balances[numeral];
        if (balance < balanceLeast) { balanceLeast = balance; }
        if (balance > balanceMost) { balanceMost = balance; }
    }

    *(int16_t*) (rangeCenter + (int16_t) (rangeRows[low] + 2 * high)) = nextRange - rangeMemorySize / 2;
    nextRange += rangeSize;

    uint16_t difference = 1;
    for (uint8_t j = 0; j < letterCount; j++) { difference += most[j] - least[j]; }

    range->low = low;
    range->high = high;
    range->size = (uint16_t) (600 * (high - low + 4)) / difference;
    range->balanceLeast = balanceLeast;
    range->balanceMost = balanceMost;
    range->balanceWidth = balanceMost - balanceLeast;
    return range;
}

// ---------------------------------------------------------------- preparation

static int findLetter (const uint8_t* codes, int count, uint8_t code) {
    for (int j = 0; j < count; j++) { if (codes[j] == code) { return j; } }
    return -1;
}

// Returns 0 if there are too many of them
static int addLetters (const char* text) {
    for (; *text; text++) {
        const uint8_t code = getLetter(*text);
        if (!code || findLetter(letterCodes, letterCount, code) >= 0) { continue; }
        if (letterCount == lettersMax) { return 0; }
        letterCodes[letterCount++] = code;
    }
    return 1;
}

static int countLetters (const char* text, uint8_t* counts) {
    int length = 0;
    for (; *text; text++) {
        const uint8_t code = getLetter(*text);
        if (!code) { continue; }
        counts[findLetter(letterCodes, letterCount, code)]++;
        length++;
    }
    return length;
}

Trouble prepareSearch (const Problem* problem) {
    numeralMax = 0;
    while (numeralMax < numeralsMax && problem->numerals[numeralMax + 1][0]) { numeralMax++; }
    if (numeralMax < 2) { return tooFewNumerals; }

    letterCount = 0;
    for (int i = 1; i <= numeralMax; i++) { if (!addLetters(problem->numerals[i])) { return tooManyLetters; } }
    if (!addLetters(problem->intro) || !addLetters(problem->last)) { return tooManyLetters; }
    wordCount = (letterCount + 3) / 4;

    otherCount = 0;
    for (const char* code = problem->alphabet; *code && problem->ones != onesNone; code++) {
        if (findLetter(letterCodes, letterCount, *code) < 0) { otherCodes[otherCount++] = *code; }
    }
    onesNow = placesNow = 0;
    ones = problem->ones;

    for (uint16_t i = 0; i < 256; i++) { bitCounts[i] = bitCounts[i >> 1] + (i & 1); }

    for (int j = 0; j < lettersMax; j++) { supplyOfText[j] = 0; }
    textLength = countLetters(problem->intro, supplyOfText) + countLetters(problem->last, supplyOfText);

    uint8_t most[lettersMax] = { 0 };
    for (int i = 1; i <= numeralMax; i++) {
        for (int j = 0; j < supplyStride; j++) { supply[i][j] = 0; }
        balances[i] = i - 1 - countLetters(problem->numerals[i], supply[i]);
        supplyMasks[i] = 0;
        for (int j = 0; j < letterCount; j++) {
            if (supply[i][j]) { supplyMasks[i] |= (uint32_t) 1 << j; }
            if (supply[i][j] > most[j]) { most[j] = supply[i][j]; }
        }
    }
    // additions don't check for overflows
    for (int j = 0; j < letterCount; j++) {
        if ((uint16_t) most[j] * (uint16_t) (letterCount + otherCount) + supplyOfText[j] > 250) { return tooManyOfOneLetter; }
    }

    for (int j = 0; j < letterCount; j++) { orderLeast[j] = orderMost[j] = j; }
    sortedLeast[0] = sortedMost[0] = 255;
    prepareRanges();
    prepareFast();
    return fine;
}

// ---------------------------------------------------------------- search

static inline uint8_t countBits (uint32_t mask) {
    const uint16_t first = mask >> 16, second = mask;
    return bitCounts[first >> 8] + bitCounts[first & 255] + bitCounts[second >> 8] + bitCounts[second & 255];
}

static uint32_t getUsed (const uint8_t* counts) {
    uint32_t mask = 0, bit = 1;
    for (uint8_t j = letterCount; j > 0; j--) {
        if (*counts++ > 1) { mask |= bit; }
        bit += bit;
    }
    return mask;
}

static void finish (const State* state) {
    if (state->placeCount + onesNow == 0) { return; }
    onFound(state->settled, onesNow);
}

static void searchPlaces (State* state) {
    if (!state->openCount) { finish(state); return; }

    // one with few numerals left, but they should also tell a lot, the same as in by-numeral/search.cpp
    keepRangesFree();
    uint8_t best = 0;
    uint16_t bestSize = 65535;
    for (uint8_t i = 0; i < state->openCount; i++) {
        const uint8_t place = state->open[i];
        const uint16_t size = findRange(state->low[place], state->high[place])->size;
        if (size < bestSize) { bestSize = size; best = i; }
    }
    const uint8_t place = state->open[best], placeCount = state->placeCount;
    const Range* range = findRange(state->used[best].low, state->used[best].high);

    // what all the others supply, and which letters that are
    Limits others;
    subtractRange(&others, &state->limits, range);
    const int16_t balanceMost = state->balance - (state->limits.balanceLeast - range->balanceLeast);
    const int16_t balanceLeast = state->balance - (state->limits.balanceMost - range->balanceMost);
    const uint32_t used = getUsed(others.least), canBeUsed = getUsed(others.most);

    const uint8_t low = state->low[place];
    for (uint8_t numeral = state->high[place]; numeral >= low; numeral--) {
        if (balances[numeral] < balanceLeast || balances[numeral] > balanceMost) { continue; }
        if (isStopped) { return; }
        tryCount++;

        const uint32_t mask = supplyMasks[numeral];
        if (countBits(used | mask) > placeCount || countBits(canBeUsed | mask) < placeCount) { continue; }

        state->low[place] = state->high[place] = numeral;
        if (!tryNumeral(state, &others, supply[numeral])) { continue; }

        State next;
        makeNext(&next, state, place);
        if (narrow(&next)) { searchPlaces(&next); }
    }
}

void search (void) {
    tryCount = 0;
    const uint8_t codeCount = letterCount + otherCount;
    const uint8_t onesMost = ones == onesNone ? 0 : codeCount;

    for (onesNow = 0; onesNow <= onesMost; onesNow++) {
        for (placesNow = 0; placesNow <= letterCount && placesNow + onesNow <= codeCount; placesNow++) {
            if (ones == onesAll && placesNow + onesNow != codeCount) { continue; }

            State state;
            state.placeCount = state.openCount = placesNow;
            state.balance = textLength;
            for (uint8_t j = 0; j < 4 * wordCount; j++) { state.settled[j] = 1 + supplyOfText[j]; }
            for (uint8_t i = 0; i < onesNow; i++) {
                for (uint8_t j = 0; j < 4 * wordCount; j++) { state.settled[j] += supply[1][j]; }
                state.balance -= balances[1];
            }
            for (uint8_t place = 0; place < placesNow; place++) {
                state.low[place] = 2;
                state.high[place] = numeralMax;
                state.open[place] = place;
            }
            if (narrow(&state)) { searchPlaces(&state); }
            if (isStopped) { return; }
        }
    }
}
