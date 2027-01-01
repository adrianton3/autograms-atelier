// The same search on the PC, to check the results: build/ad-hoc-host <language> <none | some | any | all> [intro] [last]
// "some" only uses letters that are in the numerals or the text, like by-numeral/search.out without more letters. "any" is what
// the cartridge calls some: it can use the whole alphabet.
#include "search.h"
#include "letters.h"
#include "sentence.h"
#include <ctype.h>
#include <stdio.h>
#include <string.h>

static Problem problem;
static char text[textMax];
static uint32_t stateCount, total, wrongCount;

static void print (const char* from) {
    for (; *from; from++) {
        if (*from & 128) { fputs(extraNames[*from & 127], stdout); } else { putchar(*from); }
    }
    putchar('\n');
}

// from UTF-8
static void read (char* to, size_t size, const char* from) {
    while (*from && --size > 0) {
        int i = 0;
        while (i < extraCount && strncmp(from, extraNames[i], strlen(extraNames[i]))) { i++; }
        *to++ = i < extraCount ? 128 + i : *from;
        from += i < extraCount ? strlen(extraNames[i]) : 1;
    }
    *to = 0;
}

void onFound (const uint8_t* counts, uint8_t ones) {
    const uint32_t ways = countWays(counts, ones);
    if (ways == 0) { return; }
    if (!writeSolution(&problem, counts, ones, text)) { printf("WRONG: "); wrongCount++; }
    print(text);
    stateCount++;
    total += ways;
}

int main (int argc, char** argv) {
    for (int i = 0; i < presetCount; i++) {
        if (argc < 3 || tolower(presets[i].name[0]) != argv[1][0] || strcmp(presets[i].name + 1, argv[1] + 1)) { continue; }

        for (int k = 0; presets[i].numerals[k]; k++) { strcpy(problem.numerals[k + 1], presets[i].numerals[k]); }
        problem.ones = argv[2][0] == 'n' ? onesNone : strcmp(argv[2], "all") ? onesSome : onesAll;
        if (!strcmp(argv[2], "any") || problem.ones == onesAll) { strcpy(problem.alphabet, presets[i].alphabet); }
        if (argc > 4) {
            read(problem.intro, sizeof(problem.intro), argv[3]);
            read(problem.last, sizeof(problem.last), argv[4]);
        }

        const Trouble trouble = prepareSearch(&problem);
        if (trouble) { printf("trouble %d\n", trouble); return 1; }
        search();
        printf("%s, ones: %s, %s: %u solutions, %u ways, %u tries\n", argv[1], argv[2], argc > 4 ? argv[3] : "", stateCount, total, tryCount);
        return wrongCount > 0;
    }
    return 1;
}
