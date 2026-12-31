// Screen, controller and timer for the Sega Genesis / Mega Drive. The interesting part is in search.s
//
// Built with -DBENCHMARK it solves all sentences right away and leaves the results in the battery backed
// RAM of the cartridge, from where a script can read them.
#include "sentence.h"
#include "font.h"

#define VDP_DATA (*(volatile uint16_t*) 0xC00000)
#define VDP_CONTROL (*(volatile uint16_t*) 0xC00004)
#define VDP_ADDRESS (*(volatile uint32_t*) 0xC00004)
#define VERSION (*(volatile uint8_t*) 0xA10001)
#define PAD_DATA (*(volatile uint8_t*) 0xA10003)
#define PAD_CONTROL (*(volatile uint8_t*) 0xA10009)

enum { columns = 40, plane = 0xC000, solutionsMax = 8 };
enum { up = 1, down = 2, left = 4, right = 8, b = 16, c = 32, a = 64, start = 128 };
enum { white = 0, yellow = 1 << 13, gray = 2 << 13 }; // palettes

extern uint8_t used[17][16];
extern const uint16_t deltaStarts[LETTER_COUNT];
void search (void);

static const Sentence* sentence;
static uint8_t solutions[solutionsMax][LETTER_COUNT];
static uint16_t solutionCount;
static char text[1024];

static volatile uint16_t frames; // for waiting
static volatile uint16_t running;
static volatile uint32_t micros;
static volatile uint32_t searchFrames;
static volatile uint16_t tenths;
static uint16_t microsPerFrame;

static inline void disableInterrupts (void) { __asm__ volatile ("move.w #0x2700, %%sr" ::: "cc", "memory"); }
static inline void enableInterrupts (void) { __asm__ volatile ("move.w #0x2000, %%sr" ::: "cc", "memory"); }

// ---------------------------------------------------------------- screen

static void setAddress (uint32_t command, uint16_t address) {
    VDP_ADDRESS = command | ((uint32_t) (address & 0x3FFF) << 16) | (address >> 14);
}

static void put (int x, int y, const char* from, uint16_t color) {
    setAddress(0x40000000, plane + y * 128 + x * 2);
    while (*from) { VDP_DATA = color | (*from++ - ' '); }
}

static void clear (int from, int to) {
    for (int y = from; y < to; y++) {
        setAddress(0x40000000, plane + y * 128);
        for (int x = 0; x < columns; x++) { VDP_DATA = 0; }
    }
}

// Breaks lines between words
static void putWrapped (int y, const char* from, uint16_t color) {
    enum { width = columns - 2 };
    char line[width + 1];

    while (*from) {
        int length = 0, end = 0;
        while (from[length] && length <= width) {
            if (from[length] == ' ') { end = length; }
            length++;
        }
        if (!from[length] && length <= width) { end = length; }

        for (int i = 0; i < end; i++) { line[i] = from[i]; }
        line[end] = 0;
        put(1, y++, line, color);

        from += end;
        while (*from == ' ') { from++; }
    }
}

static char* appendNumber (char* to, uint16_t number, int decimals) {
    char digits[6];
    int length = 0;
    do {
        digits[length++] = '0' + number % 10;
        number /= 10;
    } while (number > 0 || length <= decimals);

    while (length > 0) {
        *to++ = digits[--length];
        if (length == decimals && decimals > 0) { *to++ = '.'; }
    }
    *to = 0;
    return to;
}

static void prepareScreen (void) {
    static const uint8_t registers[] = {
        0x04, 0x64, plane >> 10, 0, 0xE000 >> 13, 0xF800 >> 9, 0, 0, 0, 0, 0xFF, 0, 0x81, 0xFC00 >> 10, 0, 2, 1, 0, 0,
    };
    for (uint16_t i = 0; i < sizeof(registers); i++) { VDP_CONTROL = 0x8000 | i << 8 | registers[i]; }

    setAddress(0x40000000, 0);
    for (uint16_t i = 0; i < 0x8000; i++) { VDP_DATA = 0; }

    setAddress(0x40000000, 0);
    for (uint16_t i = 0; i < sizeof(font) / sizeof(*font); i++) {
        for (int y = 0; y < 8; y++) {
            uint32_t pixels = 0;
            for (int x = 0; x < 8; x++) {
                pixels = pixels << 4 | (x >= 1 && x <= 5 ? font[i][x - 1] >> y & 1 : 0);
            }
            VDP_DATA = pixels >> 16;
            VDP_DATA = pixels;
        }
    }

    static const uint16_t colors[] = { 0x0EEE, 0x00CE, 0x0888 };
    setAddress(0xC0000000, 0);
    VDP_DATA = 0x0200; // background
    for (int i = 0; i < 3; i++) {
        setAddress(0xC0000000, i * 32 + 2);
        VDP_DATA = colors[i];
    }

    setAddress(0x40000010, 0); // vertical scroll
    VDP_DATA = 0;
    VDP_DATA = 0;
}

// ---------------------------------------------------------------- controller and timer

static uint8_t readPad (void) {
    PAD_CONTROL = 0x40;
    PAD_DATA = 0x40;
    __asm__ volatile ("nop\n nop\n nop\n nop");
    const uint8_t first = PAD_DATA;
    PAD_DATA = 0;
    __asm__ volatile ("nop\n nop\n nop\n nop");
    const uint8_t second = PAD_DATA;
    PAD_DATA = 0x40;
    return ~((first & 0x3F) | (second & 0x30) << 2);
}

static void waitFrame (void) {
    const uint16_t now = frames;
    while (frames == now) {}
}

// Waits for a button that was not already held down
static uint8_t waitButton (void) {
    static uint8_t previous;
    while (1) {
        waitFrame();
        const uint8_t current = readPad();
        const uint8_t pressed = current & ~previous;
        previous = current;
        if (pressed) { return pressed; }
    }
}

static void showTime (void) {
    char line[16];
    char* end = appendNumber(line, tenths, 1);
    *end++ = ' ';
    *end++ = 's';
    *end = 0;
    put(1, 4, line, yellow);
}

void onFrame (void) {
    frames++;
    if (!running) { return; }

    searchFrames++;
    micros += microsPerFrame;
    if (micros >= 100000) {
        micros -= 100000;
        tenths++;
        showTime();
    }
}

// ---------------------------------------------------------------- the rest

static void showSolution (int index) {
    writeSentence(sentence, solutions[index], text);
    disableInterrupts();
    clear(8, 20);
    putWrapped(8, text, white);
    char* end = text;
    for (const char* from = "Solution "; *from; from++) { *end++ = *from; }
    appendNumber(end, index + 1, 0);
    clear(6, 7);
    put(1, 6, text, gray);
    enableInterrupts();
}

#ifdef BENCHMARK
static volatile uint8_t* save;

static void log (const char* from) {
    for (; *from; from++) { *save = *from; save += 2; }
}

static void logNumber (uint32_t number) {
    char hex[10];
    for (int i = 0; i < 8; i++) { hex[i] = "0123456789abcdef"[number >> (28 - 4 * i) & 15]; }
    hex[8] = '\n';
    hex[9] = 0;
    log(hex);
}
#endif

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
    char* end = text;
    for (const char* from = sentence->intro; *from; from++) { *end++ = *from; }
    for (const char* from = " ... "; *from; from++) { *end++ = *from; }
    for (const char* from = sentence->last; *from; from++) { *end++ = *from; }
    *end = 0;

    disableInterrupts();
    clear(0, 28);
    put(1, 2, text, white);
    enableInterrupts();

    solutionCount = 0;
    micros = searchFrames = tenths = 0;
    waitFrame();
    running = 1;
    countUsed(sentence, used[0]);
    search();
    running = 0;

    end = appendNumber(text, solutionCount, 0);
    for (const char* from = solutionCount == 1 ? " solution, search complete" : " solutions, search complete"; *from;) {
        *end++ = *from++;
    }
    *end = 0;
    disableInterrupts();
    showTime();
    put(1, 22, text, yellow);
    enableInterrupts();
}

int main (void) {
    microsPerFrame = VERSION & 0x40 ? 20120 : 16688; // Europe : everywhere else
    prepareScreen();
    enableInterrupts();

#ifdef BENCHMARK
    save = (volatile uint8_t*) 0x200001;
    for (int i = 0; i < sentenceCount; i++) {
        sentence = &sentences[i];
        log("> "); log(sentence->intro); log(" ... "); log(sentence->last); log("\n");
        solve();
        log("frames ");
        logNumber(searchFrames);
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
