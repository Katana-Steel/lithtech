// Input from the page. The page writes events into a SharedArrayBuffer ring (web/run/browser/input.mjs),
// and the Worker drains it once per frame into SDL's event queue. The engine then reads SDL as on Linux.
#include "web_input.h"

#include <SDL.h>
#include <emscripten.h>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <deque>

// SDL internals. Without SDL video, nothing sets the keymap, and only these functions update the
// key state that SDL_GetKeyboardState returns.
extern "C" int SDL_KeyboardInit(void);
extern "C" int SDL_SendKeyboardKey(Uint8 state, SDL_Scancode scancode);
extern "C" int SDL_SendKeyboardText(const char *text);
extern "C" void SDL_GetDefaultKeymap(SDL_Keycode *keymap);
extern "C" void SDL_SetKeymap(int start, const SDL_Keycode *keys, int length, SDL_bool send_event);

namespace {

// Keep in step with EVENT in web/run/browser/input.mjs.
enum WebEventType : int32_t {
	kKeyDown = 1,
	kKeyUp = 2,
	kText = 3,
	kButtonDown = 4,
	kButtonUp = 5,
	kReleaseAll = 6,
	kKeyCap = 7,
};

constexpr int kMaxEvents = 256;
constexpr int kEventInts = 4;
constexpr int32_t kPositionScale = 65536;

struct Frame {
	int32_t events[kMaxEvents * kEventInts];
	// dx, dy, wheel notches, absolute x, absolute y (0..65535 of the canvas), lost events.
	int32_t motion[6];
};

Frame g_frame;
bool g_buttons[4];
int g_lastX = -1;
int g_lastY = -1;
bool g_wantsLock = false;
// The page's layout: SDL_GetKeyFromScancode gives the key cap names of the controls screen.
SDL_Keycode g_keymap[SDL_NUM_SCANCODES];

}

EM_JS(int, web_input_take, (int32_t *events, int maxEvents, int32_t *motion), {
	return Module.webInput ? Module.webInput.take(HEAP32, events, maxEvents, motion) : 0;
});

EM_JS(void, web_input_want_pointer_lock, (int want), {
	if (Module.webInput) Module.webInput.wantPointerLock(!!want);
});

static void PushButton(int button, bool down, int x, int y)
{
	if (button < 1 || button > 3 || g_buttons[button] == down)
		return;
	g_buttons[button] = down;
	SDL_Event e = {};
	e.type = down ? SDL_MOUSEBUTTONDOWN : SDL_MOUSEBUTTONUP;
	e.button.button = static_cast<Uint8>(button);
	e.button.state = down ? SDL_PRESSED : SDL_RELEASED;
	e.button.clicks = 1;
	e.button.x = x;
	e.button.y = y;
	SDL_PushEvent(&e);
}

static void ReleaseAll()
{
	int nKeys = 0;
	const Uint8 *pKeys = SDL_GetKeyboardState(&nKeys);
	for (int i = 0; i < nKeys; ++i)
	{
		if (pKeys[i])
			SDL_SendKeyboardKey(SDL_RELEASED, static_cast<SDL_Scancode>(i));
	}
	for (int b = 1; b <= 3; ++b)
		PushButton(b, false, g_lastX, g_lastY);
}

static void SendText(uint32_t cp)
{
	char text[5] = {};
	if (cp < 0x80) {
		text[0] = static_cast<char>(cp);
	} else if (cp < 0x800) {
		text[0] = static_cast<char>(0xC0 | (cp >> 6));
		text[1] = static_cast<char>(0x80 | (cp & 0x3F));
	} else if (cp < 0x10000) {
		text[0] = static_cast<char>(0xE0 | (cp >> 12));
		text[1] = static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
		text[2] = static_cast<char>(0x80 | (cp & 0x3F));
	} else {
		text[0] = static_cast<char>(0xF0 | (cp >> 18));
		text[1] = static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
		text[2] = static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
		text[3] = static_cast<char>(0x80 | (cp & 0x3F));
	}
	SDL_SendKeyboardText(text);
}

static bool SetKeyCap(int scancode, int codePoint)
{
	if (scancode <= SDL_SCANCODE_UNKNOWN || scancode >= SDL_NUM_SCANCODES || codePoint <= ' ')
	{
		printf("web input: bad key cap event, scancode %d, character U+%04X\n", scancode, codePoint);
		return false;
	}
	if (g_keymap[scancode] == codePoint)
		return false;
	SDL_Keycode usKeymap[SDL_NUM_SCANCODES];
	SDL_GetDefaultKeymap(usKeymap);
	if (usKeymap[scancode] != codePoint)
		printf("web input: the key at scancode %d (%s) is U+%04X on this layout\n", scancode,
			SDL_GetScancodeName(static_cast<SDL_Scancode>(scancode)), codePoint);
	g_keymap[scancode] = codePoint;
	return true;
}

static std::deque<std::string> g_consoleCommands;

// The Worker allocates the text with stringToNewUTF8. This function frees it.
extern "C" EMSCRIPTEN_KEEPALIVE void web_console_command(char *pText)
{
	g_consoleCommands.emplace_back(pText);
	free(pText);
}

bool web_take_console_command(std::string &command)
{
	if (g_consoleCommands.empty())
		return false;
	command = g_consoleCommands.front();
	g_consoleCommands.pop_front();
	return true;
}

void web_input_init()
{
	SDL_KeyboardInit();
	SDL_GetDefaultKeymap(g_keymap);
	if (SDL_GetEventState(SDL_TEXTINPUT) != SDL_ENABLE)
	{
		printf("web input: SDL text input events were off, turning them on\n");
		SDL_EventState(SDL_TEXTINPUT, SDL_ENABLE);
	}
}

void web_input_pump(int screenWidth, int screenHeight, bool wantsPointerLock)
{
	if (wantsPointerLock != g_wantsLock)
	{
		g_wantsLock = wantsPointerLock;
		web_input_want_pointer_lock(wantsPointerLock);
	}

	const int n = web_input_take(g_frame.events, kMaxEvents, g_frame.motion);
	const int32_t *m = g_frame.motion;
	if (m[5] > 0)
		printf("web input: the ring was full, %d events lost\n", m[5]);

	const int x = static_cast<int>(static_cast<int64_t>(m[3]) * screenWidth / kPositionScale);
	const int y = static_cast<int>(static_cast<int64_t>(m[4]) * screenHeight / kPositionScale);
	if (m[0] != 0 || m[1] != 0 || x != g_lastX || y != g_lastY)
	{
		SDL_Event e = {};
		e.type = SDL_MOUSEMOTION;
		e.motion.x = x;
		e.motion.y = y;
		e.motion.xrel = m[0];
		e.motion.yrel = m[1];
		SDL_PushEvent(&e);
		g_lastX = x;
		g_lastY = y;
	}

	bool bKeymapChanged = false;
	for (int i = 0; i < n; ++i)
	{
		const int32_t *ev = &g_frame.events[i * kEventInts];
		switch (ev[0])
		{
		case kKeyDown:
		case kKeyUp:
			SDL_SendKeyboardKey(ev[0] == kKeyDown ? SDL_PRESSED : SDL_RELEASED, static_cast<SDL_Scancode>(ev[1]));
			break;
		case kText:
			SendText(static_cast<uint32_t>(ev[1]));
			break;
		case kButtonDown:
		case kButtonUp: {
			const int bx = static_cast<int>(static_cast<int64_t>(ev[2]) * screenWidth / kPositionScale);
			const int by = static_cast<int>(static_cast<int64_t>(ev[3]) * screenHeight / kPositionScale);
			PushButton(ev[1], ev[0] == kButtonDown, bx, by);
			break;
		}
		case kReleaseAll:
			ReleaseAll();
			break;
		case kKeyCap:
			bKeymapChanged |= SetKeyCap(ev[1], ev[2]);
			break;
		default:
			printf("web input: unknown event type %d\n", ev[0]);
			break;
		}
	}

	if (bKeymapChanged)
		SDL_SetKeymap(0, g_keymap, SDL_NUM_SCANCODES, SDL_FALSE);

	if (m[2] != 0)
	{
		SDL_Event e = {};
		e.type = SDL_MOUSEWHEEL;
		e.wheel.y = m[2];
		SDL_PushEvent(&e);
	}
}
