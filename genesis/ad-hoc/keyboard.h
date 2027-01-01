// A keyboard on the screen
#pragma once
#include "../console.h"

// Lets the player change a text, returns when it is done. `length` is how long it can get, `cursor` is where it starts
void editText (const char* title, char* text, int length, int cursor);
