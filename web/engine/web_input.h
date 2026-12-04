#pragma once

// Call once after SDL_Init.
void web_input_init();

// Call once per frame, before the engine reads SDL events. The screen size scales the absolute
// mouse position. wantsPointerLock tells the page to lock the pointer (game play) or to free it (menus).
void web_input_pump(int screenWidth, int screenHeight, bool wantsPointerLock);

// Test hook: the page queues a console command (self.lithtechConsole). Returns false when the queue is empty.
#include <string>
bool web_take_console_command(std::string &command);
