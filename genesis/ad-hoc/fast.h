// What search.c and fast.s share. fast.s knows the offsets in these structs
#pragma once
#include "search.h"

enum {
    supplyStride = 32,
    rangeMemorySize = 40 * 1024,
    rounds = 2, // see narrow
};

// What any numeral from `low` to `high` can supply
typedef struct {
    uint8_t low, high;
    uint16_t size; // the place with the smallest one is next
    int16_t balanceLeast, balanceMost, balanceWidth;
    uint8_t letters[]; // 4 * wordCount times the least, then just as many times the most
} Range;

// How often everything together contains each letter, plus 1
typedef struct {
    uint8_t least[lettersMax], most[lettersMax];
    int16_t balanceLeast, balanceMost;
} Limits;

typedef struct {
    uint8_t settled[lettersMax];                  // how often each letter is supplied by what is certain, plus 1
    uint8_t low[lettersMax], high[lettersMax];    // for each place, the one with the highest numeral is first
    uint8_t open[lettersMax];                     // the places that are not settled yet
    uint8_t openCount, placeCount;
    int16_t balance;                              // what the balances of the open places have to add up to
    Limits limits;                                // what everything supplies, for the ranges in `used`
    struct { uint8_t low, high; } used[lettersMax]; // one for each in `open`
} State;

extern uint8_t wordCount; // letters are added in groups of four
extern uint8_t supply[numeralsMax + 1][supplyStride];
extern int16_t balances[numeralsMax + 1];
extern uint8_t orderLeast[lettersMax], orderMost[lettersMax];
extern uint8_t sortedLeast[lettersMax + 4], sortedMost[lettersMax + 4];

// Everything about ranges is relative to the middle of their memory, so that 16 bits are enough. Where a range is can be found
// at rangeRows[low] + 2 * high, 0 means that there is none yet
extern uint8_t rangeMemory[rangeMemorySize];
#define rangeCenter (rangeMemory + rangeMemorySize / 2)
extern int16_t rangeRows[numeralsMax + 1];
extern uint16_t nextRange, lastRange; // the end of the ranges, and how far that may go

const Range* makeRange (uint8_t low, uint8_t high);
void forgetRanges (void);

// Has to be called before findRange is used for all places, otherwise the ones that it found first may be gone after that
static inline void keepRangesFree (void) { if (nextRange > lastRange) { forgetRanges(); } }

static inline const Range* findRange (uint8_t low, uint8_t high) {
    const int16_t offset = *(const int16_t*) (rangeCenter + (int16_t) (rangeRows[low] + 2 * high));
    return offset ? (const Range*) (rangeCenter + offset) : makeRange(low, high);
}

void prepareFast (void); // once letterCount and wordCount are known

// to = from - range, without the balances
void subtractRange (Limits* to, const Limits* from, const Range* range);

// Adds what a numeral supplies to `others` and sorts that into sortedLeast and sortedMost. Returns 0 if those can't be the same
// as the numerals. `state` already has the numeral in its place
int tryNumeral (const State* state, const Limits* others, const uint8_t* supply);

// Copies the state and narrows it down with what tryNumeral left in sortedLeast and sortedMost
void makeNext (State* next, const State* state, uint8_t place);

// Finds out how low and how high the numerals of all places can be, returns 0 if this can't turn out right anymore.
// It would take more rounds until nothing changes anymore, but it is quicker to go on with the next numeral before that
int narrow (State* state);
