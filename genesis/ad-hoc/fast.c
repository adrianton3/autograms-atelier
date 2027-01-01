// What fast.s does, in C. Only for the PC
#include "fast.h"

void prepareFast (void) {}

void subtractRange (Limits* to, const Limits* from, const Range* range) {
    const uint8_t* least = range->letters;
    const uint8_t* most = least + 4 * wordCount;
    for (int j = 0; j < 4 * wordCount; j++) {
        to->least[j] = from->least[j] - least[j];
        to->most[j] = from->most[j] - most[j];
    }
}

// Highest first. `order` has the letters in the order from the last time
static void sortLetters (uint8_t* order, const uint8_t* values, uint8_t* sorted) {
    for (int i = 0; i < letterCount; i++) {
        const uint8_t letter = order[i], value = values[letter];
        int to = i;
        for (; value > sorted[to]; to--) { // sorted[0] is 255
            sorted[to + 1] = sorted[to];
            order[to] = order[to - 1];
        }
        sorted[to + 1] = value;
        order[to] = letter;
    }
}

int tryNumeral (const State* state, const Limits* others, const uint8_t* supply) {
    uint8_t values[lettersMax];

    for (int j = 0; j < 4 * wordCount; j++) { values[j] = others->least[j] + supply[j]; }
    sortLetters(orderLeast, values, sortedLeast);
    for (int i = 0; i < state->placeCount; i++) { if (sortedLeast[i + 1] > state->high[i]) { return 0; } }

    for (int j = 0; j < 4 * wordCount; j++) { values[j] = others->most[j] + supply[j]; }
    sortLetters(orderMost, values, sortedMost);
    for (int i = 0; i < state->placeCount; i++) { if (sortedMost[i + 1] < state->low[i]) { return 0; } }

    return 1;
}

static uint8_t max (uint8_t a, uint8_t b) { return a > b ? a : b; }
static uint8_t min (uint8_t a, uint8_t b) { return a < b ? a : b; }

void makeNext (State* next, const State* state, uint8_t place) {
    const uint8_t numeral = state->low[place];

    for (int j = 0; j < 4 * wordCount; j++) { next->settled[j] = state->settled[j]; }
    next->openCount = state->openCount;
    next->placeCount = state->placeCount;
    next->balance = state->balance;
    for (int i = 0; i < state->openCount; i++) { next->open[i] = state->open[i]; }

    for (int i = 0; i < state->placeCount; i++) {
        // the places before it can't be lower and the ones after it can't be higher
        next->low[i] = max(max(state->low[i], sortedLeast[i + 1]), i < place ? numeral : 0);
        next->high[i] = min(min(state->high[i], sortedMost[i + 1]), i > place ? numeral : 255);
    }
}

int narrow (State* state) {
    Limits* const limits = &state->limits;

    for (int round = 0; round < rounds; round++) {
        keepRangesFree();
        const Range* ranges[lettersMax];
        int16_t balanceLeast = 0, balanceMost = 0;
        int count = 0;
        for (int i = 0; i < state->openCount; i++) {
            const uint8_t place = state->open[i], low = state->low[place], high = state->high[place];
            if (low == high) {
                for (int j = 0; j < 4 * wordCount; j++) { state->settled[j] += supply[low][j]; }
                state->balance -= balances[low];
                continue;
            }
            if (low > high) { return 0; } // makeNext doesn't check this
            const Range* range = findRange(low, high);
            balanceLeast += range->balanceLeast;
            balanceMost += range->balanceMost;
            state->open[count] = place;
            state->used[count].low = low;
            state->used[count].high = high;
            ranges[count++] = range;
        }
        state->openCount = count;
        limits->balanceLeast = balanceLeast;
        limits->balanceMost = balanceMost;

        // how far the balances could be off in either direction
        const int16_t spareLeast = state->balance - balanceLeast, spareMost = balanceMost - state->balance;
        if (spareLeast < 0 || spareMost < 0) { return 0; }

        for (int j = 0; j < 4 * wordCount; j++) {
            limits->least[j] = limits->most[j] = state->settled[j];
            for (int i = 0; i < count; i++) {
                limits->least[j] += ranges[i]->letters[j];
                limits->most[j] += ranges[i]->letters[4 * wordCount + j];
            }
        }

        // the numerals have to be the same as the counts, and both are sorted
        int isChanged = 0;
        sortLetters(orderLeast, limits->least, sortedLeast);
        if (state->placeCount < letterCount && sortedLeast[state->placeCount + 1] > 1) { return 0; } // too many letters
        for (int i = 0; i < state->placeCount; i++) {
            const uint8_t value = sortedLeast[i + 1];
            if (value <= state->low[i]) { continue; }
            if (value > state->high[i]) { return 0; }
            state->low[i] = value;
            isChanged = 1;
        }
        sortLetters(orderMost, limits->most, sortedMost);
        for (int i = 0; i < state->placeCount; i++) {
            const uint8_t value = sortedMost[i + 1];
            if (value >= state->high[i]) { continue; }
            if (value < state->low[i]) { return 0; }
            state->high[i] = value;
            isChanged = 1;
        }

        // the balance of each numeral has to make up for the others
        const int16_t spare = spareLeast < spareMost ? spareLeast : spareMost;
        for (int i = 0; i < count; i++) {
            if (ranges[i]->balanceWidth <= spare) { continue; }
            const int16_t from = ranges[i]->balanceMost - spareMost, to = ranges[i]->balanceLeast + spareLeast;
            const uint8_t place = state->open[i];
            uint8_t low = state->low[place], high = state->high[place];
            while (low <= high && (balances[low] < from || balances[low] > to)) { low++; }
            if (low > high) { return 0; }
            while (balances[high] < from || balances[high] > to) { high--; }
            if (low != state->low[place] || high != state->high[place]) { isChanged = 1; }
            state->low[place] = low;
            state->high[place] = high;
        }

        if (!isChanged) { return 1; }
    }
    return 1;
}
