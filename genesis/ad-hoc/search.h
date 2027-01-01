// The ad hoc search for a console with 64 KB of RAM. It takes any list of numerals, nothing is prepared on a PC.
#pragma once
#include <stdint.h>

enum {
    numeralsMax = 99,
    numeralLengthMax = 31,
    lettersMax = 28, // that are in the numerals or the text; multiple of 4
    wordsMax = lettersMax / 4,
    alphabetMax = 35,
};

// Entries like "one x" for letters that appear nowhere else: none, any number, or as many as it takes for a pangram
typedef enum { onesNone, onesSome, onesAll } Ones;

// What to search for. Letters are single bytes, see letters.h
typedef struct {
    char numerals[numeralsMax + 1][numeralLengthMax + 1]; // numerals[3] is "three @'s"; an empty one is the end
    char intro[40], last[16];                             // both empty for a reflexicon
    char alphabet[alphabetMax + 1];                       // the letters that can be used for `ones`
    uint8_t ones;
} Problem;

typedef enum {
    fine, tooFewNumerals, tooManyLetters, tooManyOfOneLetter,
} Trouble;

extern uint8_t letterCount, placesNow, onesNow;
extern uint8_t letterCodes[lettersMax];  // the letters that are searched
extern uint8_t otherCodes[alphabetMax];  // the ones of the alphabet that can only be used as "one x"
extern uint8_t otherCount;
extern volatile uint8_t isStopped;       // set it to stop the search
extern uint32_t tryCount;

Trouble prepareSearch (const Problem* problem);
void search (void);

// Called by the search. counts[j] belongs to letterCodes[j], and 1 means that it isn't used. `ones` more letters that appear
// nowhere else are needed
void onFound (const uint8_t* counts, uint8_t ones);
