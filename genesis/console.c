#include "console.h"
#include "font.h"

#define VDP_DATA (*(volatile uint16_t*) 0xC00000)
#define VDP_CONTROL (*(volatile uint16_t*) 0xC00004)
#define VDP_ADDRESS (*(volatile uint32_t*) 0xC00004)
#define VERSION (*(volatile uint8_t*) 0xA10001)
#define PAD_DATA (*(volatile uint8_t*) 0xA10003)
#define PAD_CONTROL (*(volatile uint8_t*) 0xA10009)

enum { plane = 0xC000, extraStart = 128 };

static volatile uint16_t frames; // for waiting

volatile uint32_t timerFrames;
void (*onTimer) (void);
static volatile uint16_t isRunning;
static uint32_t micros, microsPerFrame;
static uint8_t tenths, seconds, minutes;
static uint16_t hours;

// ---------------------------------------------------------------- screen

static void setAddress (uint32_t command, uint16_t address) {
    VDP_ADDRESS = command | ((uint32_t) (address & 0x3FFF) << 16) | (address >> 14);
}

void put (int x, int y, const char* from, uint16_t color) {
    setAddress(0x40000000, plane + y * 128 + x * 2);
    while (*from) { VDP_DATA = color | ((uint8_t) *from++ - ' '); }
}

void clear (int from, int to) {
    for (int y = from; y < to; y++) {
        setAddress(0x40000000, plane + y * 128);
        for (int x = 0; x < columns; x++) { VDP_DATA = 0; }
    }
}

void putWrapped (int y, const char* from, uint16_t color) {
    enum { width = columns - 2 };
    char line[width + 1];

    while (*from && y < rows) {
        int length = 0, end = 0;
        while (from[length] && length <= width) {
            if (from[length] == ' ') { end = length; }
            length++;
        }
        if (!from[length] && length <= width) { end = length; }
        if (end == 0) { end = width; } // a very long word

        for (int i = 0; i < end; i++) { line[i] = from[i]; }
        line[end] = 0;
        put(1, y++, line, color);

        from += end;
        while (*from == ' ') { from++; }
    }
}

char* appendText (char* to, const char* from) {
    while (*from) { *to++ = *from++; }
    *to = 0;
    return to;
}

// Divides by 10 and returns the remainder
static uint16_t takeDigit (uint32_t* number) {
    uint32_t first = *number >> 16, second = *number & 0xFFFF; // the instruction has 16 bits for the result
    __asm__ ("divu.w #10, %0" : "+d" (first) :: "cc");
    second |= first & 0xFFFF0000;
    __asm__ ("divu.w #10, %0" : "+d" (second) :: "cc");
    *number = first << 16 | (second & 0xFFFF);
    return second >> 16;
}

char* appendNumber (char* to, uint32_t number, int decimals) {
    char digits[11];
    int length = 0;
    do {
        digits[length++] = '0' + takeDigit(&number);
    } while (number > 0 || length <= decimals);

    while (length > 0) {
        *to++ = digits[--length];
        if (length == decimals && decimals > 0) { *to++ = '.'; }
    }
    *to = 0;
    return to;
}

static void addTile (uint16_t index, const uint8_t glyph[5]) {
    setAddress(0x40000000, index * 32);
    for (int y = 0; y < 8; y++) {
        uint32_t pixels = 0;
        for (int x = 0; x < 8; x++) { pixels = pixels << 4 | (x >= 1 && x <= 5 ? glyph[x - 1] >> y & 1 : 0); }
        VDP_DATA = pixels >> 16;
        VDP_DATA = pixels;
    }
}

void addGlyph (uint8_t code, const uint8_t glyph[5]) { addTile(code - ' ', glyph); }

void prepareScreen (void) {
    static const uint8_t registers[] = {
        0x04, 0x64, plane >> 10, 0, 0xE000 >> 13, 0xF800 >> 9, 0, 0, 0, 0, 0xFF, 0, 0x81, 0xFC00 >> 10, 0, 2, 1, 0, 0,
    };
    for (uint16_t i = 0; i < sizeof(registers); i++) { VDP_CONTROL = 0x8000 | i << 8 | registers[i]; }

    setAddress(0x40000000, 0);
    for (uint16_t i = 0; i < 0x8000; i++) { VDP_DATA = 0; }

    for (uint16_t i = 0; i < sizeof(font) / sizeof(*font); i++) { addTile(i, font[i]); }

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

    microsPerFrame = VERSION & 0x40 ? 20120 : 16688; // Europe : everywhere else
}

// ---------------------------------------------------------------- controller

__attribute__((weak)) uint8_t readPad (void) { // weak, so that a test can press the buttons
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

void waitFrame (void) {
    const uint16_t now = frames;
    while (frames == now) {}
}

uint8_t waitButton (void) {
    enum { repeatAfter = 20, repeatEvery = 4 }; // frames
    static uint8_t previous, held;
    while (1) {
        waitFrame();
        const uint8_t current = readPad();
        const uint8_t pressed = current & ~previous;
        held = current && current == previous ? held + 1 : 0;
        previous = current;
        if (pressed) { return pressed; }
        if (held == repeatAfter) {
            held -= repeatEvery;
            if (current & (up | down | left | right)) { return current & (up | down | left | right); }
        }
    }
}

// ---------------------------------------------------------------- timer

static void showTime (void) {
    char line[24];
    char* end = line;
    if (hours) {
        end = appendText(appendNumber(end, hours, 0), " h ");
        end = appendText(appendNumber(end, minutes, 0), " min  ");
    } else if (minutes) {
        end = appendText(appendNumber(end, minutes, 0), " min ");
        end = appendText(appendNumber(end, seconds, 0), " s ");
    } else {
        end = appendText(appendNumber(end, seconds * 10 + tenths, 1), " s");
    }
    put(1, 4, line, yellow);
}

void startTimer (void) {
    disableInterrupts();
    micros = timerFrames = tenths = seconds = minutes = hours = 0;
    enableInterrupts();
    waitFrame();
    isRunning = 1;
}

void stopTimer (void) {
    isRunning = 0;
    disableInterrupts();
    showTime();
    enableInterrupts();
}

// Called for every frame, see boot.s
void onFrame (void) {
    frames++;
    if (!isRunning) { return; }

    timerFrames++;
    micros += microsPerFrame;
    if (micros >= 100000) {
        micros -= 100000;
        if (++tenths == 10) { tenths = 0; seconds++; }
        if (seconds == 60) { seconds = 0; minutes++; }
        if (minutes == 60) { minutes = 0; hours++; }
        showTime();
    }
    if (onTimer) { onTimer(); }
}

// ---------------------------------------------------------------- for the benchmarks

static uint16_t saved;

void log (const char* from) {
    for (; *from; from++, saved += 2) { ((volatile uint8_t*) 0x200001)[saved] = *from; }
}

void logNumber (uint32_t number) {
    char hex[10];
    for (int i = 0; i < 8; i++) { hex[i] = "0123456789abcdef"[number >> (28 - 4 * i) & 15]; }
    hex[8] = '\n';
    hex[9] = 0;
    log(hex);
}
