// Screen, controller and timer of the Sega Genesis / Mega Drive
#pragma once
#include <stdint.h>

enum { columns = 40, rows = 28 };
enum { up = 1, down = 2, left = 4, right = 8, b = 16, c = 32, a = 64, start = 128 };
enum { white = 0, yellow = 1 << 13, gray = 2 << 13 }; // palettes

// While the timer runs it draws in between, so nothing else may draw then without disabling the interrupts
static inline void disableInterrupts (void) { __asm__ volatile ("move.w #0x2700, %%sr" ::: "cc", "memory"); }
static inline void enableInterrupts (void) { __asm__ volatile ("move.w #0x2000, %%sr" ::: "cc", "memory"); }

void prepareScreen (void);
void addGlyph (uint8_t code, const uint8_t glyph[5]); // for characters from 128 on, in the format of font.h
void put (int x, int y, const char* from, uint16_t color);
void putWrapped (int y, const char* from, uint16_t color); // breaks lines between words
void clear (int from, int to); // lines

// Both return the new end
char* appendText (char* to, const char* from);
char* appendNumber (char* to, uint32_t number, int decimals);

uint8_t readPad (void);
uint8_t waitButton (void); // waits for one that was not already held down; directions repeat after a while
void waitFrame (void);

// Shows the time on line 4 while it runs, and calls `onTimer` for every frame
extern volatile uint32_t timerFrames;
extern void (*onTimer) (void);
void startTimer (void);
void stopTimer (void);

// Writes to the battery backed RAM of the cartridge, from where a script can read it
void log (const char* from);
void logNumber (uint32_t number);
