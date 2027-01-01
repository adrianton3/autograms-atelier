// The menus of the version without tables. The search is in search.c and fast.s
//
// Built with -DBENCHMARK it looks for the reflexicons of most languages right away and leaves the results in the battery backed
// RAM of the cartridge, from where a script can read them.
#include "../console.h"
#include "keyboard.h"
#include "letters.h"
#include "sentence.h"

enum { solutionsMax = 24, textOwn = 100, introLengthMax = 36 }; // that is what fits on the screen

static Problem problem;
static int presetIndex, presetBase; // the first one is presetCount for a changed list, the other one is where it came from
static int textIndex;               // 0: no text, otherwise one more than the index of the intro in the preset

static struct { uint8_t counts[lettersMax], ones; } solutions[solutionsMax];
static uint32_t solutionCount;
static char text[textMax];

static void copyText (char* to, const char* from) { *appendText(to, from) = 0; }

// A list without a text doesn't need an "and" before the last letter, a sentence does
static void setIntro (const char* intro) {
    if (!problem.intro[0]) { copyText(problem.last, presets[presetBase].last); }
    if (!intro[0]) { problem.last[0] = 0; }
    copyText(problem.intro, intro);
}

static int countNumerals (void) {
    int count = 0;
    while (count < numeralsMax && problem.numerals[count + 1][0]) { count++; }
    return count;
}

static void usePreset (int index) {
    const Preset* preset = &presets[index];
    int i = 1;
    for (const char* const* numeral = preset->numerals; *numeral; numeral++) { copyText(problem.numerals[i++], *numeral); }
    for (; i <= numeralsMax; i++) { problem.numerals[i][0] = 0; }

    copyText(problem.alphabet, preset->alphabet);
    problem.intro[0] = problem.last[0] = 0;
    textIndex = 0;
    presetIndex = presetBase = index;
}

// ---------------------------------------------------------------- saving

// Changed numerals are kept in the battery backed RAM of the cartridge, which only has every second byte
#define SAVED ((volatile uint8_t*) 0x200001)
enum { savedMark = 0xA7, savedStart = 3 };

static uint8_t getChecksum (void) {
    uint8_t sum = savedMark;
    for (uint16_t i = 0; i < sizeof(problem.numerals); i++) { sum = sum * 3 + SAVED[2 * (savedStart + i)]; }
    return sum;
}

static int isSaved (void) { return SAVED[0] == savedMark && SAVED[2] < presetCount && SAVED[4] == getChecksum(); }

static void saveNumerals (void) {
    const char* from = problem.numerals[0];
    for (uint16_t i = 0; i < sizeof(problem.numerals); i++) { SAVED[2 * (savedStart + i)] = from[i]; }
    SAVED[0] = savedMark;
    SAVED[2] = presetBase;
    SAVED[4] = getChecksum();
}

static void useSaved (void) {
    usePreset(SAVED[2]);
    char* to = problem.numerals[0];
    for (uint16_t i = 0; i < sizeof(problem.numerals); i++) { to[i] = SAVED[2 * (savedStart + i)]; }
    presetIndex = presetCount;
}

static const char* getName (void) { return presetIndex == presetCount ? "Your own" : presets[presetIndex].name; }

// ---------------------------------------------------------------- numerals

static int getLength (const char* of) {
    int length = 0;
    while (of[length]) { length++; }
    return length;
}

static int isSame (const char* first, const char* second) {
    while (*first && *first == *second) { first++; second++; }
    return *first == *second;
}

// Where the part with the letter starts: " @'s" in "two @'s"
static int findEnding (const char* numeral) {
    for (int i = 0; numeral[i]; i++) {
        if (numeral[i] == '@') { return i > 0 && numeral[i - 1] == ' ' ? i - 1 : i; }
    }
    return getLength(numeral);
}

// Fills in what an empty numeral probably looks like: "thirty-two @'s" follows from "twenty @'s", "twenty-two @'s" and
// "thirty @'s". Returns where the cursor should be
static int suggest (uint16_t index) { // 16 bits, because a 68000 can't divide more
    char* to = problem.numerals[index];

    if (index > 30 && index % 10 > 0) {
        const char* const twenty = problem.numerals[20];
        const char* const similar = problem.numerals[20 + index % 10];
        const char* const tens = problem.numerals[index - index % 10];
        const int twentyEnd = findEnding(twenty), tensEnd = findEnding(tens);

        for (int i = 0; i < getLength(similar); i++) {
            int same = 0;
            while (same < twentyEnd && similar[i + same] == twenty[same]) { same++; }
            if (same < twentyEnd || getLength(similar) - twentyEnd + tensEnd > numeralLengthMax) { continue; }

            for (int k = 0; k < i; k++) { *to++ = similar[k]; }
            for (int k = 0; k < tensEnd; k++) { *to++ = tens[k]; }
            copyText(to, similar + i + twentyEnd);
            return findEnding(problem.numerals[index]);
        }
    }

    // otherwise only the ending of the one before it
    const char* const previous = problem.numerals[index - 1];
    copyText(to, previous + findEnding(previous));
    return 0;
}

static void drawNumerals (int top, int selected, int count) {
    disableInterrupts();
    clear(3, 24);
    for (int i = top; i < top + 21 && i <= numeralsMax && i <= count + 1; i++) {
        char number[8];
        const int y = 3 + i - top;
        appendNumber(number, i, 0);
        put(1, y, i == selected ? ">" : " ", yellow);
        put(i < 10 ? 4 : 3, y, number, gray);
        put(6, y, i <= count ? problem.numerals[i] : "...", i == selected ? white : gray);
    }
    enableInterrupts();
}

static void editNumerals (void) {
    int top = 1, selected = 1, isAsked = 0, isNew = 1;

    while (1) {
        const int count = countNumerals();
        if (isNew) {
            disableInterrupts();
            clear(0, rows);
            put(1, 1, "NUMERALS", yellow);
            put(11, 1, getName(), gray);
            enableInterrupts();
            isNew = 0;
        }
        if (selected < top) { top = selected; }
        if (selected > top + 20) { top = selected - 20; }
        drawNumerals(top, selected, count);
        disableInterrupts();
        clear(25, 27);
        put(1, 25, "A: change  B: back  Left/Right: page", gray);
        put(1, 26, isAsked ? "C again: remove all of them" : "C: start with an empty list", isAsked ? yellow : gray);
        enableInterrupts();

        const uint8_t button = waitButton();
        const int last = count < numeralsMax ? count + 1 : count;
        const int wasAsked = isAsked;
        isAsked = 0;
        int isChanged = 0;

        if (button & (b | start)) { return; }
        if (button & up && selected > 1) { selected--; }
        if (button & down && selected < last) { selected++; }
        if (button & left) { selected = selected > 20 ? selected - 20 : 1; }
        if (button & right) { selected = selected + 20 < last ? selected + 20 : last; }

        if (button & c && !wasAsked) { isAsked = 1; }
        if (button & c && wasAsked) {
            for (int i = 1; i <= numeralsMax; i++) { problem.numerals[i][0] = 0; }
            selected = 1;
            isChanged = 1;
        }
        if (button & a) {
            char* const numeral = problem.numerals[selected];
            char before[numeralLengthMax + 1];
            copyText(before, numeral);
            const int cursor = numeral[0] ? findEnding(numeral) : suggest(selected);
            char title[24];
            appendNumber(appendText(title, "Numeral for "), selected, 0);
            editText(title, numeral, numeralLengthMax, cursor);
            isChanged = !isSame(numeral, before);
            isNew = 1;
            if (numeral[0] && selected < numeralsMax) { selected++; }
        }
        if (isChanged) {
            presetIndex = presetCount;
            saveNumerals();
            isNew = 1;
        }
    }
}

// ---------------------------------------------------------------- search

static void showSolution (uint32_t index, const uint8_t* counts, uint8_t ones) {
    const int isRight = writeSolution(&problem, counts, ones, text);
    char line[64];
    char* end = appendNumber(appendText(line, "Solution "), index + 1, 0);
    const uint32_t ways = countWays(counts, ones);
    if (ways > 1) { appendText(appendNumber(appendText(end, ", one of "), ways, 0), " ways"); }

    disableInterrupts();
    clear(7, 25);
    put(1, 7, isRight ? line : "Something is wrong with this one", isRight ? gray : yellow);
    putWrapped(9, text, white);
    enableInterrupts();
}

// Called by the search
void onFound (const uint8_t* counts, uint8_t ones) {
    if (countWays(counts, ones) == 0) { return; }

    if (solutionCount < solutionsMax) {
        for (int j = 0; j < letterCount; j++) { solutions[solutionCount].counts[j] = counts[j]; }
        solutions[solutionCount].ones = ones;
    }
    showSolution(solutionCount++, counts, ones);

#ifdef BENCHMARK
    log(text);
    log("\n");
#endif
}

static void showProgress (int isOver) {
    char line[64];
    char* end = line;
    if (!isOver) {
        end = appendText(appendNumber(end, placesNow, 0), " letters, ");
        if (onesNow) { end = appendText(appendNumber(end, onesNow, 0), " once, "); }
    }
    end = appendText(appendNumber(end, tryCount, 0), " tries");
    while (end < line + columns - 1) { *end++ = ' '; } // over what was there before
    *end = 0;
    put(1, 5, line, gray);
}

// Called for every frame during the search
static void watchSearch (void) {
    if (readPad() & b) { isStopped = 1; }
    if ((timerFrames & 15) == 0) { showProgress(0); }
}

static const char* const troubles[] = {
    "", "There have to be at least 2 numerals", "More than 28 different letters", "There is too much of one letter",
};

static void solve (void) {
    disableInterrupts();
    clear(0, rows);
    put(1, 1, getName(), yellow);
    if (problem.intro[0] || problem.last[0]) {
        appendText(appendText(appendText(text, problem.intro), " ... "), problem.last);
        putWrapped(2, text, white);
    } else {
        put(1, 2, "Only the list", white);
    }
    put(1, 26, "B: stop", gray);
    enableInterrupts();

    solutionCount = 0;
    isStopped = 0;
    onTimer = watchSearch;
    startTimer();
    const Trouble trouble = prepareSearch(&problem);
    if (trouble == fine) { search(); }
    stopTimer();

    char* end = appendNumber(text, solutionCount, 0);
    end = appendText(end, solutionCount == 1 ? " solution, " : " solutions, ");
    appendText(end, isStopped ? "stopped" : "search complete");
    disableInterrupts();
    if (trouble == fine) { showProgress(1); }
    clear(25, 27);
    put(1, 25, trouble ? troubles[trouble] : text, yellow);
    put(1, 26, solutionCount > solutionsMax ? "Left/Right: the first 24  Start: back"
        : solutionCount > 1 ? "Left/Right: solutions  Start: back" : "Start: back", gray);
    enableInterrupts();
}

static void browse (void) {
    const int count = solutionCount < solutionsMax ? solutionCount : solutionsMax;
    int shown = count - 1;
    if (solutionCount > solutionsMax) { showSolution(shown, solutions[shown].counts, solutions[shown].ones); }

    while (1) {
        const uint8_t button = waitButton();
        if (button & (start | a | c)) { return; }
        const int next = button & left && shown > 0 ? shown - 1 : button & right && shown < count - 1 ? shown + 1 : shown;
        if (next != shown) {
            shown = next;
            showSolution(shown, solutions[shown].counts, solutions[shown].ones);
        }
    }
}

// ---------------------------------------------------------------- menu

enum { itemNumerals, itemIntro, itemLast, itemOnes, itemSearch, itemCount };

static void drawItem (int item, int selected, const char* label, const char* value) {
    const int y = 4 + 4 * item;
    put(1, y, item == selected ? ">" : " ", yellow);
    put(3, y, label, item == selected ? yellow : gray);
    put(3, y + 1, value, item == selected ? white : gray);
}

static void drawMenu (int selected) {
    static const char* const onesNames[] = { "left out", "some can be added, as \"one x\"", "all of them are added: a pangram" };
    static const char* const help[] = {
        "Left/Right: language  A: look, change", "Left/Right: suggestions  A: write one", "A: change", "Left/Right: change",
        "A: start",
    };
    char line[48];

    disableInterrupts();
    clear(0, rows);
    put(1, 1, "AUTOGRAMS", yellow);
    put(12, 1, "with any numerals", gray);

    appendNumber(appendText(appendText(line, getName()), ", up to "), countNumerals(), 0);
    drawItem(itemNumerals, selected, "Numerals", line);
    drawItem(itemIntro, selected, "Text before the list", problem.intro[0] ? problem.intro : "none, only the list");
    drawItem(itemLast, selected, "Text before the last letter", problem.last[0] ? problem.last : "none");
    drawItem(itemOnes, selected, "Letters that appear nowhere else", onesNames[problem.ones]);
    drawItem(itemSearch, selected, "Start the search", "");
    put(1, 26, help[selected], gray);
    enableInterrupts();
}

// What comes after or before one of `count` choices
static int getNext (int current, int step, int count) {
    const int next = current + step;
    return next < 0 ? count - 1 : next >= count ? 0 : next;
}

static void changeItem (int item, int step) {
    if (item == itemNumerals) {
        const int count = presetCount + isSaved();
        const int next = getNext(presetIndex, step, count);
        if (next == presetCount) { useSaved(); } else { usePreset(next); }
    }
    if (item == itemIntro) {
        const char* const* intros = presets[presetBase].intros;
        int count = 1;
        while (intros[count - 1]) { count++; }
        textIndex = textIndex == textOwn ? 0 : getNext(textIndex, step, count);
        setIntro(textIndex ? intros[textIndex - 1] : "");
    }
    if (item == itemOnes) { problem.ones = getNext(problem.ones, step, onesAll + 1); }
}

int main (void) {
    prepareScreen();
    for (int i = 0; i < extraCount; i++) { addGlyph(128 + i, extras[i].columns); }
    enableInterrupts();

#ifdef BENCHMARK
    for (int i = 0; i < presetCount; i++) {
        const char first = presets[i].name[0];
        if (first == 'G' || first == 'L' || first == 'R' || first == 'S') { continue; } // from 12 minutes to several hours
        usePreset(i);
        log("> "); log(presets[i].name); log("\n");
        solve();
        log("tries ");
        logNumber(tryCount);
        log("frames ");
        logNumber(timerFrames);
    }
    log("done\n");
    while (1) {}
#endif

    usePreset(0);
    int selected = 0;
    while (1) {
        drawMenu(selected);
        const uint8_t button = waitButton();
        if (button & up && selected > 0) { selected--; }
        if (button & down && selected < itemCount - 1) { selected++; }
        if (button & left) { changeItem(selected, -1); }
        if (button & right) { changeItem(selected, 1); }

        if (button & start || (button & (a | c) && selected == itemSearch)) {
            solve();
            browse();
        } else if (button & (a | c)) {
            if (selected == itemNumerals) { editNumerals(); }
            if (selected == itemIntro) {
                copyText(text, problem.intro);
                editText("Text before the list", text, introLengthMax, getLength(text));
                setIntro(text);
                textIndex = text[0] ? textOwn : 0;
            }
            if (selected == itemLast) {
                editText("Text before the last letter", problem.last, sizeof(problem.last) - 1, getLength(problem.last));
            }
            if (selected == itemOnes) { changeItem(itemOnes, 1); }
        }
    }
}
