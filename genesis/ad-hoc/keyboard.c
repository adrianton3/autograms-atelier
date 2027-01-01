#include "keyboard.h"
#include "letters.h"

enum { keysPerRow = 11, keyTop = 9, textTop = 4, before = '<', after = '>' }; // those two move the cursor

static char keys[80];
static int keyCount;

static void prepareKeys (void) {
    keyCount = 0;
    for (const char* from = "abcdefghijklmnopqrstuvwxyz@'-,.:&<>"; *from; from++) { keys[keyCount++] = *from; }
    for (int i = 0; i < extraCount; i++) { keys[keyCount++] = 128 + i; }
}

static void drawKey (uint16_t index, int isSelected) { // 16 bits, because a 68000 can't divide more
    const char key[] = { isSelected ? '[' : ' ', keys[index], isSelected ? ']' : ' ', 0 };
    put(2 + index % keysPerRow * 3, keyTop + index / keysPerRow * 2, key, isSelected ? yellow : white);
}

static void drawText (const char* text, int cursor) {
    disableInterrupts();
    clear(textTop, textTop + 2);
    put(1, textTop, text, white);
    put(1 + cursor, textTop + 1, "^", yellow);
    enableInterrupts();
}

void editText (const char* title, char* text, int length, int cursor) {
    static int selected; // stays where it was the last time

    prepareKeys();
    disableInterrupts();
    clear(0, rows);
    put(1, 2, title, gray);
    for (int i = 0; i < keyCount; i++) { drawKey(i, i == selected); }
    put(1, 24, "A: type   B: delete   C: space", gray);
    put(1, 25, "@: the letter goes here, like two @'s", gray);
    put(1, 26, "Start: done", gray);
    enableInterrupts();

    while (1) {
        drawText(text, cursor);
        const uint8_t button = waitButton();
        if (button & start) { return; }

        int next = selected;
        if (button & left) { next = selected > 0 ? selected - 1 : keyCount - 1; }
        if (button & right) { next = selected < keyCount - 1 ? selected + 1 : 0; }
        if (button & up) { next = selected >= keysPerRow ? selected - keysPerRow : selected; }
        if (button & down) { next = selected + keysPerRow < keyCount ? selected + keysPerRow : selected; }
        if (next != selected) {
            disableInterrupts();
            drawKey(selected, 0);
            drawKey(selected = next, 1);
            enableInterrupts();
        }

        const char key = button & c ? ' ' : keys[selected];
        int end = 0;
        while (text[end]) { end++; }

        if (button & b && cursor > 0) {
            cursor--;
            for (int i = cursor; i < end; i++) { text[i] = text[i + 1]; }
        }
        if (button & a && key == before) {
            if (cursor > 0) { cursor--; }
        } else if (button & a && key == after) {
            if (cursor < end) { cursor++; }
        } else if (button & (a | c) && end < length) {
            for (int i = end + 1; i > cursor; i--) { text[i] = text[i - 1]; }
            text[cursor++] = key;
        }
    }
}
