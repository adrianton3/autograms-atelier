#include "sentence.h"
#include "letters.h"

static int contains (const char* text, char code) {
    for (; *text; text++) { if (*text == code) { return 1; } }
    return 0;
}

static char* append (char* to, const char* from) {
    while (*from) { *to++ = *from++; }
    return to;
}

// How often a letter should appear, 0 if it could still be used as "one x" and -1 if the search doesn't know it
static int getCount (const uint8_t* counts, uint8_t code) {
    for (int j = 0; j < letterCount; j++) { if (letterCodes[j] == code) { return counts[j] > 1 ? counts[j] : 0; } }
    for (int j = 0; j < otherCount; j++) { if (otherCodes[j] == code) { return 0; } }
    return -1;
}

int writeSolution (const Problem* problem, const uint8_t* counts, uint8_t ones, char* text) {
    static uint8_t claimed[256];
    for (int code = 0; code < 256; code++) { claimed[code] = 0; }

    // the alphabet first, then the letters that are not in it
    char codes[256];
    char* codesEnd = append(codes, problem->alphabet);
    *codesEnd = 0;
    for (int code = 'a'; code < 128 + extraCount; code++) {
        if ((code <= 'z' || code >= 128) && !contains(problem->alphabet, code)) { *codesEnd++ = code; }
    }

    int entryCount = ones;
    for (int j = 0; j < letterCount; j++) { entryCount += counts[j] > 1; }

    int isLetterNamed = 0;
    for (int i = 1; i <= numeralsMax && problem->numerals[i][0]; i++) { isLetterNamed |= contains(problem->numerals[i], '@'); }

    char* to = append(text, problem->intro);
    if (to > text && *text >= 'a' && *text <= 'z') { *text -= 'a' - 'A'; }

    int entryIndex = 0;
    for (const char* code = codes; code < codesEnd; code++) {
        int count = getCount(counts, *code);
        if (count < 0 || (count == 0 && ones == 0)) { continue; }
        if (count == 0) { count = 1; ones--; }
        if (to - text > textMax - 80) { return 0; }

        entryIndex++;
        const int isLast = entryIndex == entryCount && problem->last[0];
        if (entryIndex > 1 && !isLast) { *to++ = ','; }
        if (isLast) { *to++ = ' '; to = append(to, problem->last); }
        if (to > text) { *to++ = ' '; }
        for (const char* from = problem->numerals[count]; *from; from++) { *to++ = *from == '@' ? *code : *from; }
        if (!isLetterNamed) { *to++ = ' '; *to++ = *code; }
        claimed[(uint8_t) *code] = count;
    }
    if (problem->intro[0]) { *to++ = '.'; }
    *to = 0;

    if (ones > 0) { return 0; }
    for (const char* from = text; *from; from++) {
        const uint8_t code = getLetter(*from);
        if (code) { claimed[code]--; }
    }
    for (int code = 0; code < 256; code++) { if (claimed[code]) { return 0; } }
    return 1;
}

uint32_t countWays (const uint8_t* counts, uint8_t ones) {
    int unused = otherCount;
    for (int j = 0; j < letterCount; j++) { unused += counts[j] == 1; }
    if (unused < ones) { return 0; }

    // Pascal's triangle, because a 68000 can't multiply numbers with 32 bits
    uint32_t ways[lettersMax + alphabetMax + 1];
    ways[0] = 1;
    for (int k = 1; k <= ones; k++) { ways[k] = 0; }
    for (int i = 0; i < unused; i++) {
        for (int k = ones; k > 0; k--) { ways[k] += ways[k - 1]; }
    }
    return ways[ones];
}
