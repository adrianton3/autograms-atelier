// The same search as in search.s, for the PC. Used to check the results of the Genesis version.
#include <stdio.h>
#include <stdlib.h>

#include "sentence.h"

extern const uint8_t signatures[NUMERAL_COUNT][LETTER_COUNT];
extern const uint32_t deltas[LETTER_COUNT][NUMERAL_COUNT];
extern const uint32_t balanceDeltas[NUMERAL_COUNT];
extern const Start starts[LETTER_COUNT][USED_MAX];
extern const uint8_t tableForDepth[LETTER_COUNT + 1];

static uint8_t* tables;
static const Sentence* sentence;
static uint8_t counts[LETTER_COUNT];
static unsigned long tried, passedFirst, passedBoth, solutions;

// `balanceHash` is for the balance that the remaining numerals need to have; it becomes part of `hash` at BALANCED_FROM
static void search (int depth, uint32_t hash, uint32_t balanceHash, const uint8_t used[LETTER_COUNT]) {
    if (depth == LETTER_COUNT) {
        char text[1024];
        if (hash == HASH_END && writeSentence(sentence, counts, text)) {
            solutions++;
            printf("%s\n", text);
        }
        return;
    }

    const Start start = starts[depth][used[depth]];
    const uint8_t* table = tables + tableForDepth[depth + 1] * 131072;
    if (depth + 1 == BALANCED_FROM) { hash += balanceHash; }

    for (int count = start.from; count < start.from + start.tries; count++) {
        const uint32_t next = hash + start.correction + deltas[depth][count];
        const uint16_t low = next, high = next >> 16;

        tried++;
        if (!(table[low ^ 0x8000] >> (high & 7) & 1)) { continue; }
        passedFirst++;
        if (!(table[65536 + (high ^ 0x8000)] >> (low & 7) & 1)) { continue; }
        passedBoth++;

        uint8_t nextUsed[LETTER_COUNT];
        for (int j = 0; j < LETTER_COUNT; j++) { nextUsed[j] = used[j] + signatures[count][j]; }
        counts[depth] = count;
        search(depth + 1, next, balanceHash + balanceDeltas[count], nextUsed);
    }
}

int main (int argc, char** argv) {
    FILE* file = argc > 1 ? fopen(argv[1], "rb") : NULL;
    if (file == NULL) { fprintf(stderr, "Usage: host <tables.bin>\n"); return 1; }
    fseek(file, 0, SEEK_END);
    const long size = ftell(file);
    rewind(file);
    tables = malloc(size);
    if (fread(tables, 1, size, file) != (size_t) size) { return 1; }

    for (int i = 0; i < sentenceCount; i++) {
        uint8_t used[LETTER_COUNT];
        sentence = &sentences[i];
        tried = passedFirst = passedBoth = solutions = 0;
        countUsed(sentence, used);
        printf("> %s ... %s\n", sentence->intro, sentence->last);

        uint32_t balanceHash = 0;
        for (int j = 0; j < LETTER_COUNT; j++) { balanceHash += BALANCE_MULTIPLIER * used[j]; }
        search(0, HASH_START, balanceHash, used);

        printf("solutions %lu\n", solutions);
        fprintf(stderr, "tried %lu, first table %lu, both %lu\n", tried, passedFirst, passedBoth);
    }
}
