// The menu and the solutions of the version with tables. The interesting part is in search.s
//
// Built with -DBENCHMARK it solves all sentences right away and leaves the results in the battery backed
// RAM of the cartridge, from where a script can read them.
#include "console.h"
#include "sentence.h"

enum { solutionsMax = 8 };

extern uint8_t used[17][16];
extern const uint16_t deltaStarts[LETTER_COUNT];
void search (void);

static const Sentence* sentence;
static uint8_t solutions[solutionsMax][LETTER_COUNT];
static uint16_t solutionCount;
static char text[1024];

static void showSolution (int index) {
    writeSentence(sentence, solutions[index], text);
    disableInterrupts();
    clear(8, 20);
    putWrapped(8, text, white);
    appendNumber(appendText(text, "Solution "), index + 1, 0);
    clear(6, 7);
    put(1, 6, text, gray);
    enableInterrupts();
}

// What the search saves on the stack at each depth; the last depth comes first
typedef struct { uint32_t base; uint32_t nextDelta; uint32_t next; } Frame;

// Called by the search
void onFound (const Frame* frame) {
    uint8_t counts[LETTER_COUNT];
    for (int j = LETTER_COUNT - 1; j >= 0; j--) {
        counts[j] = ((uint16_t) (frame++)->nextDelta - deltaStarts[j]) / 4 - 1;
    }

    if (!writeSentence(sentence, counts, text) || solutionCount == solutionsMax) { return; }

#ifdef BENCHMARK
    log(text);
    log("\n");
#endif

    for (int j = 0; j < LETTER_COUNT; j++) { solutions[solutionCount][j] = counts[j]; }
    showSolution(solutionCount++);
}

static void solve (void) {
    appendText(appendText(appendText(text, sentence->intro), " ... "), sentence->last);

    disableInterrupts();
    clear(0, 28);
    put(1, 2, text, white);
    enableInterrupts();

    solutionCount = 0;
    startTimer();
    countUsed(sentence, used[0]);
    search();
    stopTimer();

    appendText(appendNumber(text, solutionCount, 0), solutionCount == 1 ? " solution, search complete" : " solutions, search complete");
    disableInterrupts();
    put(1, 22, text, yellow);
    enableInterrupts();
}

int main (void) {
    prepareScreen();
    enableInterrupts();

#ifdef BENCHMARK
    for (int i = 0; i < sentenceCount; i++) {
        sentence = &sentences[i];
        log("> "); log(sentence->intro); log(" ... "); log(sentence->last); log("\n");
        solve();
        log("frames ");
        logNumber(timerFrames);
    }
    log("done\n");
    while (1) {}
#endif

    int selected = 0;
    while (1) {
        disableInterrupts();
        clear(0, 28);
        put(1, 2, "AUTOGRAMS", yellow);
        for (int i = 0; i < sentenceCount; i++) {
            put(1, 5 + 2 * i, i == selected ? ">" : " ", yellow);
            put(3, 5 + 2 * i, sentences[i].intro, i == selected ? white : gray);
            put(27, 5 + 2 * i, "...", gray);
            put(31, 5 + 2 * i, sentences[i].last, i == selected ? white : gray);
        }
        put(1, 25, "Up/Down: choose  Start: search", gray);
        enableInterrupts();

        const uint8_t button = waitButton();
        if (button & up && selected > 0) { selected--; }
        if (button & down && selected < sentenceCount - 1) { selected++; }
        if (!(button & (start | a | c))) { continue; }

        sentence = &sentences[selected];
        solve();

        disableInterrupts();
        put(1, 25, solutionCount > 1 ? "Left/Right: solutions  Start: back" : "Start: back", gray);
        enableInterrupts();

        int shown = solutionCount - 1;
        while (1) {
            const uint8_t pressed = waitButton();
            if (pressed & (start | a | b | c)) { break; }
            if (pressed & left && shown > 0) { showSolution(--shown); }
            if (pressed & right && shown < solutionCount - 1) { showSolution(++shown); }
        }
    }
}
