#define DEFINE_TABLES
#include "sentence.h"

const Sentence sentences[] = {
    { "This pangram contains", "and" },
    { "This pangram contains", "&" },
    { "This pangram lists", "and" },
    { "This pangram comprises", "and" },
    { "This pangram employs", "and" },
};
const int sentenceCount = sizeof(sentences) / sizeof(*sentences);

static void countLetters (const char* text, uint8_t counts[26]) {
    for (; *text; text++) {
        const char lower = *text | 32;
        if (lower >= 'a' && lower <= 'z') { counts[lower - 'a']++; }
    }
}

static int isSearched (char letter) {
    for (const char* other = ORDER; *other; other++) {
        if (*other == letter) { return 1; }
    }
    return 0;
}

// Letters that are not part of any numeral only appear in the intro and next to their own count
static void countFixed (const Sentence* sentence, uint8_t counts[26]) {
    for (int i = 0; i < 26; i++) { counts[i] = 0; }
    countLetters(sentence->intro, counts);
    countLetters(sentence->last, counts);
    for (int i = 0; i < 26; i++) { counts[i]++; }
}

void countUsed (const Sentence* sentence, uint8_t used[LETTER_COUNT]) {
    uint8_t fixed[26], total[26];
    countFixed(sentence, fixed);
    for (int i = 0; i < 26; i++) { total[i] = fixed[i]; }

    for (int i = 0; i < 26; i++) {
        if (isSearched('a' + i)) { continue; }
        for (const char* text = numerals[fixed[i]]; *text; text++) {
            if (*text >= 'a' && *text <= 'z') { total[*text - 'a']++; }
        }
    }

    for (int j = 0; j < LETTER_COUNT; j++) { used[j] = total[ORDER[j] - 'a']; }
}

static char* append (char* to, const char* text) {
    while (*text) { *to++ = *text++; }
    return to;
}

int writeSentence (const Sentence* sentence, const uint8_t counts[LETTER_COUNT], char* text) {
    uint8_t claimed[26], actual[26];
    countFixed(sentence, claimed);
    for (int j = 0; j < LETTER_COUNT; j++) { claimed[ORDER[j] - 'a'] = counts[j]; }

    char* to = append(text, sentence->intro);
    for (int i = 0; i < 26; i++) {
        if (i == 25) { *to++ = ' '; to = append(to, sentence->last); }
        *to++ = ' ';
        for (const char* from = numerals[claimed[i]]; *from; from++) { *to++ = *from == '@' ? 'a' + i : *from; }
        if (i < 24) { *to++ = ','; }
    }
    *to++ = '.';
    *to = 0;

    for (int i = 0; i < 26; i++) { actual[i] = 0; }
    countLetters(text, actual);
    for (int i = 0; i < 26; i++) {
        if (claimed[i] == 0 || claimed[i] != actual[i]) { return 0; }
    }
    return 1;
}
