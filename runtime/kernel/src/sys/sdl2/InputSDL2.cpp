#include "bdefs.h"
#include "input.h"
#include <SDL.h>
#ifdef WIN32
#include "dsys_interface.h"
#include "dinput.h"
#else
#include "linuxdsys.h"
#endif
#include "sdl2_scancode_to_dinput.h"
#include <algorithm>
#include <string>
#include <unordered_map>
#include <vector>

#define SPECIAL_MOUSEX	-50000
#define SPECIAL_MOUSEY	-50001
#define SPECIAL_MOUSECLICK_LEFT	 -50002
#define SPECIAL_MOUSECLICK_RIGHT -50003
#define SPECIAL_MOUSEWHEEL_UP	 -50004
#define SPECIAL_MOUSEWHEEL_DOWN -50005

// A keyboard key is a physical key position (SDL scancode), as a DirectInput key number.
// So a binding keeps its key on every keyboard layout, as in retail.
struct SDL2Key
{
	const char *m_pName;
	int key; // SDL_Scancode, or a SPECIAL_MOUSE* value
	float m_Scale;
};

struct ISAction
{
	char m_Name[100];
	int m_Code;
	ISAction *m_pNext;
};

struct ISBinding
{
	char m_deviceName[32];
	float m_ranges[2];
	SDL2Key *m_pKey;
	ISAction *m_pAction;
	ISBinding *m_pNext;
};


std::unordered_map<std::string, ISAction*> g_sdl2_actions;
std::vector<ISBinding*> g_sdl2_bindings;

int g_key_state[SDL_NUM_SCANCODES];
int g_click_state[2];
int g_mousewheel;

SDL2Key g_Keys[] =
{
	"X-axis", SPECIAL_MOUSEX, 1.0f,
	"Y-axis", SPECIAL_MOUSEY, 1.0f,

	"Button 0", SPECIAL_MOUSECLICK_LEFT, 1.0f,
	"Button 1", SPECIAL_MOUSECLICK_RIGHT, 1.0f,

	"Mousewheel Up", SPECIAL_MOUSEWHEEL_UP, 1.0f,
	"Mousewheel Down", SPECIAL_MOUSEWHEEL_DOWN, 1.0f,

	"Left Alt", SDL_SCANCODE_LALT,  1.0f,
	"Right Alt", SDL_SCANCODE_RALT, 1.0f,

	"A", SDL_SCANCODE_A, 1.0f,
	"B", SDL_SCANCODE_B, 1.0f,
	"C", SDL_SCANCODE_C, 1.0f,
	"D", SDL_SCANCODE_D, 1.0f,
	"E", SDL_SCANCODE_E, 1.0f,
	"F", SDL_SCANCODE_F, 1.0f,
	"G", SDL_SCANCODE_G, 1.0f,
	"H", SDL_SCANCODE_H, 1.0f,
	"I", SDL_SCANCODE_I, 1.0f,
	"J", SDL_SCANCODE_J, 1.0f,
	"K", SDL_SCANCODE_K, 1.0f,
	"L", SDL_SCANCODE_L, 1.0f,
	"M", SDL_SCANCODE_M, 1.0f,
	"N", SDL_SCANCODE_N, 1.0f,
	"O", SDL_SCANCODE_O, 1.0f,
	"P", SDL_SCANCODE_P, 1.0f,
	"Q", SDL_SCANCODE_Q, 1.0f,
	"R", SDL_SCANCODE_R, 1.0f,
	"S", SDL_SCANCODE_S, 1.0f,
	"T", SDL_SCANCODE_T, 1.0f,
	"U", SDL_SCANCODE_U, 1.0f,
	"V", SDL_SCANCODE_V, 1.0f,
	"W", SDL_SCANCODE_W, 1.0f,
	"X", SDL_SCANCODE_X, 1.0f,
	"Y", SDL_SCANCODE_Y, 1.0f,
	"Z", SDL_SCANCODE_Z, 1.0f,

	"1", SDL_SCANCODE_1, 1.0f,
	"2", SDL_SCANCODE_2, 1.0f,
	"3", SDL_SCANCODE_3, 1.0f,
	"4", SDL_SCANCODE_4, 1.0f,
	"5", SDL_SCANCODE_5, 1.0f,
	"6", SDL_SCANCODE_6, 1.0f,
	"7", SDL_SCANCODE_7, 1.0f,
	"8", SDL_SCANCODE_8, 1.0f,
	"9", SDL_SCANCODE_9, 1.0f,
	"0", SDL_SCANCODE_0, 1.0f,

	"F1", SDL_SCANCODE_F1, 1.0f,
	"F2", SDL_SCANCODE_F2, 1.0f,
	"F3", SDL_SCANCODE_F3, 1.0f,
	"F4", SDL_SCANCODE_F4, 1.0f,
	"F5", SDL_SCANCODE_F5, 1.0f,
	"F6", SDL_SCANCODE_F6, 1.0f,
	"F7", SDL_SCANCODE_F7, 1.0f,
	"F8", SDL_SCANCODE_F8, 1.0f,
	"F9", SDL_SCANCODE_F9, 1.0f,
	"F10", SDL_SCANCODE_F10, 1.0f,
	"F11", SDL_SCANCODE_F11, 1.0f,
	"F12", SDL_SCANCODE_F12, 1.0f,

	"Numpad 1", SDL_SCANCODE_KP_1, 1.0f,
	"Numpad 2", SDL_SCANCODE_KP_2, 1.0f,
	"Numpad 3", SDL_SCANCODE_KP_3, 1.0f,
	"Numpad 4", SDL_SCANCODE_KP_4, 1.0f,
	"Numpad 5", SDL_SCANCODE_KP_5, 1.0f,
	"Numpad 6", SDL_SCANCODE_KP_6, 1.0f,
	"Numpad 7", SDL_SCANCODE_KP_7, 1.0f,
	"Numpad 8", SDL_SCANCODE_KP_8, 1.0f,
	"Numpad 9", SDL_SCANCODE_KP_9, 1.0f,
	"Numpad 0", SDL_SCANCODE_KP_0, 1.0f,
	"Numpad +", SDL_SCANCODE_KP_PLUS, 1.0f,
	"Numpad -", SDL_SCANCODE_KP_MINUS, 1.0f,
	"Numpad *", SDL_SCANCODE_KP_MULTIPLY, 1.0f,
	"Numpad /", SDL_SCANCODE_KP_DIVIDE, 1.0f,
	"Numpad .", SDL_SCANCODE_KP_PERIOD, 1.0f,
	"Numpad Enter", SDL_SCANCODE_KP_ENTER, 1.0f,

	"Up Arrow", SDL_SCANCODE_UP, 1.0f,
	"Left Arrow", SDL_SCANCODE_LEFT, 1.0f,
	"Down Arrow", SDL_SCANCODE_DOWN, 1.0f,
	"Right Arrow", SDL_SCANCODE_RIGHT, 1.0f,
	"PgUp", SDL_SCANCODE_PAGEUP, 1.0f,
	"PgDn", SDL_SCANCODE_PAGEDOWN, 1.0f,
	"Home", SDL_SCANCODE_HOME, 1.0f,
	"End", SDL_SCANCODE_END, 1.0f,
	"Insert", SDL_SCANCODE_INSERT, 1.0f,

	"Backspace", SDL_SCANCODE_BACKSPACE, 1.0f,
	"Tab", SDL_SCANCODE_TAB, 1.0f,
	"Enter", SDL_SCANCODE_RETURN, 1.0f,
	"Left Ctrl", SDL_SCANCODE_LCTRL, 1.0f,
	"Right Ctrl", SDL_SCANCODE_RCTRL, 1.0f,
	"Left Shift", SDL_SCANCODE_LSHIFT, 1.0f,
	"Right Shift", SDL_SCANCODE_RSHIFT, 1.0f,
	"Space", SDL_SCANCODE_SPACE, 1.0f,
	"CapsLock", SDL_SCANCODE_CAPSLOCK, 1.0f,
	"Delete", SDL_SCANCODE_DELETE, 1.0f,

	// Retail profiles bind these keys, for example the Tron light cycle camera keys ";" and "'".
	"Semicolon", SDL_SCANCODE_SEMICOLON, 1.0f,
	"Apostrophe", SDL_SCANCODE_APOSTROPHE, 1.0f,
	"Comma", SDL_SCANCODE_COMMA, 1.0f,
	"Period", SDL_SCANCODE_PERIOD, 1.0f,
	"Slash", SDL_SCANCODE_SLASH, 1.0f,
	"Backslash", SDL_SCANCODE_BACKSLASH, 1.0f,
	"Left Bracket", SDL_SCANCODE_LEFTBRACKET, 1.0f,
	"Right Bracket", SDL_SCANCODE_RIGHTBRACKET, 1.0f,
	"Minus", SDL_SCANCODE_MINUS, 1.0f,
	"Equals", SDL_SCANCODE_EQUALS, 1.0f,
	"Grave", SDL_SCANCODE_GRAVE, 1.0f,
	"OEM 102", SDL_SCANCODE_NONUSBACKSLASH, 1.0f
};
#define NUM_KEYS (sizeof(g_Keys)/sizeof(g_Keys[0]))

static int SDLScanCodeToKeyNum(int sc)
{
	if (sc < 0 || sc >= SDL_NUM_SCANCODES)
		return 0;
	return scanCodeToKeyNum[sc];
}

static SDL2Key* FindKeyOfScancode(int sc)
{
	for (size_t i = 0; i < NUM_KEYS; i++)
	{
		if (g_Keys[i].key == sc)
			return &g_Keys[i];
	}
	return nullptr;
}

// The name of the key cap on the current layout, as the DirectInput key names of retail:
// on a French keyboard, the ";" position shows "M". The game fonts are Latin-1.
static void GetKeyDisplayName(const SDL2Key* pKey, char* pszName, size_t nNameLen)
{
	LTStrCpy(pszName, pKey->m_pName, nNameLen);
	if (pKey->key < 0)
		return;
	SDL_Keycode sym = SDL_GetKeyFromScancode((SDL_Scancode)pKey->key);
	if (sym <= ' ' || (sym >= SDLK_DELETE && sym < 0xA0) || sym > 0xFF)
		return;
	if (sym >= 'a' && sym <= 'z')
		sym -= 'a' - 'A';
	else if (sym >= 0xE0 && sym <= 0xFE && sym != 0xF7)
		sym -= 0x20;
	pszName[0] = (char)sym;
	pszName[1] = 0;
}

SDL2Key* input_sdl2_FindKey(const char *pName, const char* deviceName, float rangelow, float rangehigh)
{
	uint32 i;
	int testCode;

	if(strlen(pName) > 2 && pName[0] == '#' && pName[1] == '#')
	{
		pName += 2;

		if(stricmp(pName, "x-axis") == 0)
		{
			return &g_Keys[0];
		}
		if(stricmp(pName, "y-axis") == 0)
		{
			return &g_Keys[1];
		}
		if(!strcmp(pName, "3") && !strcmp(deviceName, "##mouse"))
		{
			return &g_Keys[2];
		}
		if(!strcmp(pName, "4") && !strcmp(deviceName, "##mouse"))
		{
			return &g_Keys[3];
		}
		if(!strcmp(pName, "z-axis"))
		{
			if (rangelow > 0.0f && rangehigh > 0.0f)
			{
				return &g_Keys[4];
			}
			if (rangelow < 0.0f && rangehigh < 0.0f)
			{
				return &g_Keys[5];
			}
			ASSERT(0);
		}

		testCode = atoi(pName);
		for(i=0; i < NUM_KEYS; i++)
		{
			if(g_Keys[i].key >= 0 && SDLScanCodeToKeyNum(g_Keys[i].key) == testCode)
			{
				return &g_Keys[i];
			}
		}
		if (testCode > 0 && strcmp(deviceName, "##mouse"))
			dsi_ConsolePrint("Input: no key has the DirectInput number %d, its binding is lost", testCode);

		// Fall below where it looks without the ##.
	}

	// Older builds saved letter keys by the cap name of the layout ("Z" on AZERTY): find that key first.
	for(i=0; i < NUM_KEYS; i++)
	{
		char szCap[32];
		GetKeyDisplayName(&g_Keys[i], szCap, sizeof(szCap));
		if(g_Keys[i].key >= 0 && szCap[1] == 0 && stricmp(pName, szCap) == 0)
		{
			return &g_Keys[i];
		}
	}

	for(i=0; i < NUM_KEYS; i++)
	{
		if(stricmp(pName, g_Keys[i].m_pName) == 0)
		{
			return &g_Keys[i];
		}
	}

	return LTNULL;
}

ISAction* input_sdl2_FindAction(const char *pName)
{
	std::string tmp{pName};
	if (g_sdl2_actions.find(tmp) != g_sdl2_actions.end())
		return g_sdl2_actions.at(tmp);

	return nullptr;
}


bool input_sdl2_init(InputMgr *pMgr, ConsoleState *pState)
{
	size_t i;
	for (i = 0; i < SDL_NUM_SCANCODES; i++)
	{
		g_key_state[i] = 0;
	}
	g_click_state[0] = g_click_state[1] = 0;
	g_mousewheel = 0;
	return true;
}

void input_sdl2_term(InputMgr *pMgr)
{
	for (auto &bind : g_sdl2_bindings)
		dfree(bind);

	for(auto &act : g_sdl2_actions)
		dfree(act.second);

	g_sdl2_bindings.clear();
	g_sdl2_actions.clear();
}

bool input_sdl2_IsInitted(InputMgr *pMgr)
{
	return true;
}

void input_sdl2_ListDevices(InputMgr *pMgr)
{
	dsi_ConsolePrint("SIMULATED INPUT ------------------");
	dsi_ConsolePrint("Only devices are keyboard and mouse");
}

long input_sdl2_PlayJoystickEffect(InputMgr *pMgr, const char* strEffectName, float x, float y)
{
	return 0;
}

void input_sdl2_ReadInput(InputMgr *pMgr, uint8 *pActionsOn, float axisOffsets[3], void* keyDowns, int* mouseclick, int* mouserel, int mousewheel)
{
	SDL_Keycode* downs = (SDL_Keycode*)keyDowns;
	memcpy(g_key_state, keyDowns, sizeof(int) * SDL_NUM_SCANCODES);
	memcpy(g_click_state, mouseclick, sizeof(int) * 2);
	g_mousewheel = mousewheel;

	axisOffsets[0] = axisOffsets[1] = axisOffsets[2] = 0.0f;

	for (auto &pBinding: g_sdl2_bindings)
	{
		float value = 0.0f;

		switch(pBinding->m_pKey->key)
		{
		case SPECIAL_MOUSEX:
			value = float(mouserel[0]) * pBinding->m_pKey->m_Scale;
			break;
		case SPECIAL_MOUSEY:
			value = float(mouserel[1]) * pBinding->m_pKey->m_Scale;
			break;
		case SPECIAL_MOUSECLICK_LEFT:
			if(mouseclick[0])
				value = 1.0f;
			break;
		case SPECIAL_MOUSECLICK_RIGHT:
			if(mouseclick[1])
				value = 1.0f;
			break;
		case SPECIAL_MOUSEWHEEL_UP:
			if(mousewheel > 0)
				value = 1.0f;
			break;
		case SPECIAL_MOUSEWHEEL_DOWN:
			if(mousewheel < 0)
				value = 1.0f;
			break;
		default:
			if(downs[pBinding->m_pKey->key] == 1)
			{
				value = 1.0f;
			}
			break;
		}

		switch(pBinding->m_pAction->m_Code)
		{
		case -1:
			axisOffsets[0] += value;
			break;
		case -2:
			axisOffsets[1] += value;
			break;
		case -3:
			axisOffsets[2] += value;
			break;
		default:
			pActionsOn[pBinding->m_pAction->m_Code] |= (uint8)value;
			break;

		}
	}
}

bool input_sdl2_FlushInputBuffers(InputMgr *pMgr)
{
	return true;
}

LTRESULT input_sdl2_ClearInput()
{
	return LT_OK;
}

void input_sdl2_AddAction(InputMgr *pMgr, const char *pActionName, int actionCode)
{
	ISAction *pAction = input_sdl2_FindAction(pActionName);

	if(pAction)
		return;

	LT_MEM_TRACK_ALLOC(pAction = (ISAction*)dalloc(sizeof(ISAction)),LT_MEM_TYPE_INPUT);
	LTStrCpy(pAction->m_Name, pActionName, sizeof(pAction->m_Name));
	pAction->m_Code = actionCode;
	pAction->m_pNext = nullptr;
	g_sdl2_actions[pActionName] = pAction;
}

bool input_sdl2_EnableDevice(InputMgr *pMgr, const char *pDeviceName)
{
	return true;
}

bool input_sdl2_ClearBindings(InputMgr *pMgr, const char *pDeviceName, const char *pTriggerName)
{
	return true;
}

bool input_sdl2_AddBinding(InputMgr *pMgr,
	const char *pDeviceName, const char *pTriggerName, const char *pActionName,
	float rangeLow, float rangeHigh)
{
	ISBinding *pBinding, *bind_cur;
	if (strlen(pDeviceName) == 0 || strlen(pActionName) == 0)
	{
		return false;
	}

	ISAction *pAction = input_sdl2_FindAction(pActionName);
	if(!pAction)
		return false;

	SDL2Key *pKey = input_sdl2_FindKey(pTriggerName, pDeviceName, rangeLow, rangeHigh);
	if(!pKey)
		return false;
    auto bind = std::find_if(g_sdl2_bindings.begin(),g_sdl2_bindings.end(),
		[pAction, pDeviceName](auto b) { return (b->m_pAction == pAction && !strcmp(b->m_deviceName, pDeviceName)); }
	);
	if (bind != g_sdl2_bindings.end())
	{
		bind_cur = *bind;
		if(bind_cur->m_pKey != pKey)
		{
			bind_cur->m_pKey = pKey;
			bind_cur->m_ranges[0] = rangeLow;
			bind_cur->m_ranges[1] = rangeHigh;
			return true;
		} else {
			// no duplicates
			return false;
		}
	}

	LT_MEM_TRACK_ALLOC(pBinding = (ISBinding*)dalloc(sizeof(ISBinding)),LT_MEM_TYPE_INPUT);
	pBinding->m_pKey = pKey;
	pBinding->m_pAction = pAction;
	strcpy(pBinding->m_deviceName, pDeviceName);
	pBinding->m_ranges[0] = rangeLow;
	pBinding->m_ranges[1] = rangeHigh;

	g_sdl2_bindings.push_back(pBinding);
	return true;
}

bool input_sdl2_ScaleTrigger(InputMgr *pMgr, const char *pDeviceName, const char *pTriggerName, float scale, float fRangeScaleMin, float fRangeScaleMax, float fRangeScalePreCenterOffset )
{
	SDL2Key *pKey = input_sdl2_FindKey(pTriggerName, pDeviceName, fRangeScaleMin, fRangeScaleMax);

	if(pKey)
	{
		pKey->m_Scale = scale;
		return true;
	}
	else
	{
		return false;
	}
}

void make_keyboard_binding(DeviceBinding* pBinding, ISBinding *bind)
{
	LTStrCpy( pBinding->strDeviceName, "Keyboard", sizeof(pBinding->strDeviceName) );
	GetKeyDisplayName(bind->m_pKey, pBinding->strTriggerName, sizeof(pBinding->strTriggerName));
	pBinding->m_nObjectId = (uint32)bind->m_pKey->key;

	// The game saves strRealName in the profile and gives it back to AddBinding.
	// It must use the "##<DirectInput key number>" form that input_sdl2_FindKey reads.
	int dik = SDLScanCodeToKeyNum(bind->m_pKey->key);
	snprintf(pBinding->strRealName, sizeof(pBinding->strRealName), "##%d", dik);
}

void make_mouse_binding(DeviceBinding* pBinding, ISBinding *bind)
{
	LTStrCpy( pBinding->strDeviceName, "Mouse", sizeof(pBinding->strDeviceName) );
	LTStrCpy( pBinding->strTriggerName, bind->m_pKey->m_pName, sizeof(pBinding->strTriggerName) );

	// The real names are the forms that input_sdl2_FindKey reads back for "##mouse".
	const char* pRealName = "";
	switch (bind->m_pKey->key) {
	case SPECIAL_MOUSEX:
		pRealName = "##x-axis";
		break;
	case SPECIAL_MOUSEY:
		pRealName = "##y-axis";
		break;
	case SPECIAL_MOUSECLICK_LEFT:
		pBinding->m_nObjectId = 1;
		pRealName = "##3";
		break;
	case SPECIAL_MOUSECLICK_RIGHT:
		pBinding->m_nObjectId = 2;
		pRealName = "##4";
		break;
	case SPECIAL_MOUSEWHEEL_UP:
		pBinding->m_nObjectId = 3;
		pBinding->pActionHead->nRangeLow = bind->m_ranges[0];
		pBinding->pActionHead->nRangeHigh = bind->m_ranges[1];
		pRealName = "##z-axis";
		break;
	case SPECIAL_MOUSEWHEEL_DOWN:
		pBinding->m_nObjectId = 4;
		pBinding->pActionHead->nRangeLow = bind->m_ranges[0];
		pBinding->pActionHead->nRangeHigh = bind->m_ranges[1];
		pRealName = "##z-axis";
		break;
	}
	LTStrCpy( pBinding->strRealName, pRealName, sizeof(pBinding->strRealName) );
}

DeviceBinding* input_sdl2_GetDeviceBindings ( uint32 nDevice )
{
	DeviceBinding* pBindingsHead = nullptr;

	for (auto &cur_bind: g_sdl2_bindings)
	{
		if (nDevice == DEVICETYPE_MOUSE && strcmp(cur_bind->m_deviceName, "##mouse"))
		{
			continue;
		}
		if (nDevice == DEVICETYPE_KEYBOARD && strcmp(cur_bind->m_deviceName, "##keyboard"))
		{
			continue;
		}
		GameAction *Action;
		LT_MEM_TRACK_ALLOC(Action = new GameAction,LT_MEM_TYPE_INPUT);
		memset( Action, 0, sizeof(GameAction) );

		Action->nActionCode = cur_bind->m_pAction->m_Code;
		LTStrCpy( Action->strActionName, cur_bind->m_pAction->m_Name, sizeof( Action->strActionName) );

		DeviceBinding* pBinding;
		LT_MEM_TRACK_ALLOC(pBinding = new DeviceBinding,LT_MEM_TYPE_INPUT);
		if( !pBinding ) break;
		memset( pBinding, 0, sizeof(DeviceBinding) );

		LTStrCpy( pBinding->strDeviceName, "Unknown", sizeof(pBinding->strDeviceName) );
		pBinding->pActionHead = Action;
		switch(nDevice)
		{
		case DEVICETYPE_MOUSE:
			make_mouse_binding(pBinding, cur_bind);
			break;
		case DEVICETYPE_KEYBOARD:
			 make_keyboard_binding(pBinding, cur_bind);
			break;
		}

		pBinding->pNext = pBindingsHead;
		pBindingsHead = pBinding;
	}

	return pBindingsHead;
}

void input_sdl2_SaveBindings(FILE *fp)
{
	for( auto &pCur : g_sdl2_actions)
		fprintf(fp, "AddAction %s %d\n", pCur.second->m_Name, pCur.second->m_Code);

	fprintf(fp, "\nenabledevice \"##keyboard\"\n");

	for (auto &cur_bind: g_sdl2_bindings)
	{
		if(!strcmp(cur_bind->m_deviceName, "##keyboard"))
		{
			auto dik = SDLScanCodeToKeyNum(cur_bind->m_pKey->key);
			fprintf(fp, "rangebind \"##keyboard\" \"##%d\" %f %f \"%s\"\n",
				dik,
				cur_bind->m_ranges[0], cur_bind->m_ranges[1],
				cur_bind->m_pAction->m_Name
			);
		}
	}

	fprintf(fp, "\nenabledevice \"##mouse\"\n");
	for(auto &cur_bind: g_sdl2_bindings)
	{
		const char *axis = nullptr;
		if(strcmp(cur_bind->m_deviceName, "##mouse")) // if not mouse binding, continue
			continue;

		if (!strcmp(cur_bind->m_pAction->m_Name, "Axis1"))
		{
			axis = "x-axis";
		}
		else if (!strcmp(cur_bind->m_pAction->m_Name, "Axis2"))
		{
			axis = "y-axis";
		} else {
			switch (cur_bind->m_pKey->key) {
			case SPECIAL_MOUSECLICK_LEFT:
				axis = "3";
				break;
			case SPECIAL_MOUSECLICK_RIGHT:
				axis = "4";
				break;
			case SPECIAL_MOUSEWHEEL_DOWN:
			case SPECIAL_MOUSEWHEEL_UP:
				axis = "z-axis";
				break;
			}
		}
		if (!axis)
			continue;

		fprintf(fp, "rangebind \"##mouse\" \"##%s\" %f %f \"%s\"\n",
			axis, cur_bind->m_ranges[0], cur_bind->m_ranges[1], cur_bind->m_pAction->m_Name);
	}

	for(int i = 0; i < NUM_KEYS; i++)
	{
		if(!stricmp(g_Keys[i].m_pName, "x-axis"))
		{
			fprintf(fp, "scale \"##mouse\" \"##x-axis\" %f\n", g_Keys[i].m_Scale);
		}
		if(!stricmp(g_Keys[i].m_pName, "y-axis"))
		{
			fprintf(fp, "scale \"##mouse\" \"##y-axis\" %f\n", g_Keys[i].m_Scale);
		}
	}
}

void input_sdl2_FreeDeviceBindings ( DeviceBinding* pBindings )
{
	DeviceBinding* pBinding = pBindings;
	while( pBinding )
	{
		GameAction* pAction = pBinding->pActionHead;
		while( pAction )
		{
			GameAction* pNext = pAction->pNext;
			delete pAction;
			pAction = pNext;
		}

		DeviceBinding* pNext = pBinding->pNext;
		delete pBinding;
		pBinding = pNext;
	}
}

// The keys and buttons that are down when a track starts. TrackDevice reports them only after a release,
// as the DirectInput buffer of retail. Else the key that starts the track binds itself.
static bool s_bTrackHeldKey[SDL_NUM_SCANCODES];
static bool s_bTrackHeldClick[2];

bool input_sdl2_StartDeviceTrack(InputMgr *pMgr, uint32 nDeviceFlags, uint32 nBufferSize)
{
	for (int i = 0; i < SDL_NUM_SCANCODES; i++)
		s_bTrackHeldKey[i] = g_ClientGlob.m_SDLInputs[i] != 0 || g_key_state[i] != 0;
	for (int i = 0; i < 2; i++)
		s_bTrackHeldClick[i] = g_ClientGlob.m_mousedown[i] != 0 || g_click_state[i] != 0;
	return true;
}

bool input_sdl2_TrackDevice(DeviceInput *pInputArray, uint32 *pnInOut)
{
	size_t i;
	uint32 cnt = 0;

	for (i = 0; i < SDL_NUM_SCANCODES; i++)
	{
		if (g_key_state[i] != 1)
			s_bTrackHeldKey[i] = false;
		if (g_key_state[i] == 1 && !s_bTrackHeldKey[i])
		{
			SDL2Key* pKey = FindKeyOfScancode((int)i);
			if (!pKey)
			{
				dsi_ConsolePrint("Input: the key of scancode %d (%s) has no binding name, it cannot be bound",
					(int)i, SDL_GetScancodeName((SDL_Scancode)i));
				continue;
			}
			pInputArray[cnt].m_DeviceType = DEVICETYPE_KEYBOARD;
			LTStrCpy(pInputArray[cnt].m_DeviceName, "##keyboard", sizeof(pInputArray[cnt].m_DeviceName) );
			pInputArray[cnt].m_ControlType = CONTROLTYPE_KEY;
			// The DirectInput key number, so that the profile keeps the "##<number>" form of retail.
			pInputArray[cnt].m_ControlCode = (uint16)SDLScanCodeToKeyNum((int)i);
			pInputArray[cnt].m_nObjectId = i;
			pInputArray[cnt].m_InputValue = 1;
			GetKeyDisplayName(pKey, pInputArray[cnt].m_ControlName, sizeof(pInputArray[cnt].m_ControlName));
			cnt++;
		}
	}

	for (i = 0; i < 2; i++)
	{
		if (g_click_state[i] != 1)
			s_bTrackHeldClick[i] = false;
		if (g_click_state[i] == 1 && !s_bTrackHeldClick[i])
		{
			pInputArray[cnt].m_DeviceType = DEVICETYPE_MOUSE;
			LTStrCpy(pInputArray[cnt].m_DeviceName, "##mouse", sizeof(pInputArray[cnt].m_DeviceName) );
			pInputArray[cnt].m_ControlType = CONTROLTYPE_BUTTON;
			pInputArray[cnt].m_ControlCode = 0;
			pInputArray[cnt].m_nObjectId = i + 1;
			pInputArray[cnt].m_InputValue = 1;
			LTStrCpy(pInputArray[cnt].m_ControlName, g_Keys[i + 2].m_pName, sizeof(pInputArray[cnt].m_ControlName) );
			cnt++;
		}
	}

	if (g_mousewheel != 0)
	{
		pInputArray[cnt].m_DeviceType = DEVICETYPE_MOUSE;
		LTStrCpy(pInputArray[cnt].m_DeviceName, "##mouse", sizeof(pInputArray[cnt].m_DeviceName) );
		pInputArray[cnt].m_ControlType = CONTROLTYPE_ZAXIS;
		pInputArray[cnt].m_ControlCode = 0;
		pInputArray[cnt].m_nObjectId = g_mousewheel > 0 ? 3 : 4;
		pInputArray[cnt].m_InputValue = g_mousewheel > 0 ? 1 : -1;
		LTStrCpy(pInputArray[cnt].m_ControlName, g_Keys[g_mousewheel > 0 ? 4 : 5].m_pName, sizeof(pInputArray[cnt].m_ControlName) );
		cnt++;
	}
	*pnInOut = cnt;
	return true;
}

bool input_sdl2_EndDeviceTrack()
{
	return true;
}

DeviceObject* input_sdl2_GetDeviceObjects ( uint32 nDeviceFlags )
{
	return LTNULL;
}

void input_sdl2_FreeDeviceObjects ( DeviceObject* pList )
{
}

bool input_sdl2_GetDeviceName ( uint32 nDeviceType, char* pStrBuffer, uint32 nBufferSize )
{
	switch (nDeviceType)
	{
	case DEVICETYPE_KEYBOARD:
		LTStrCpy( pStrBuffer, "##keyboard", nBufferSize );
		break;
	case DEVICETYPE_MOUSE:
		LTStrCpy( pStrBuffer, "##mouse", nBufferSize );
		break;
	default:
		return false;
		break;
	}

	return true;
}

bool input_sdl2_IsDeviceEnabled ( const char* pDeviceName )
{
	return true;
}

static bool input_sdl2_GetDeviceObjectName( char const* pszDeviceName, uint32 nDeviceObjectId,
	char* pszDeviceObjectName, uint32 nDeviceObjectNameLen )
{
	return true;
}

InputMgr g_InputSDL2Mgr =
{
	input_sdl2_init,
	input_sdl2_term,
	input_sdl2_IsInitted,
	input_sdl2_ListDevices,
	input_sdl2_PlayJoystickEffect,
	input_sdl2_ReadInput,
	input_sdl2_FlushInputBuffers,
	input_sdl2_ClearInput,
	input_sdl2_AddAction,
	input_sdl2_EnableDevice,
	input_sdl2_ClearBindings,
	input_sdl2_AddBinding,
	input_sdl2_ScaleTrigger,
	input_sdl2_GetDeviceBindings,
	input_sdl2_FreeDeviceBindings,
	input_sdl2_StartDeviceTrack,
	input_sdl2_TrackDevice,
	input_sdl2_EndDeviceTrack,
	input_sdl2_GetDeviceObjects,
	input_sdl2_FreeDeviceObjects,
	input_sdl2_GetDeviceName,
	input_sdl2_GetDeviceObjectName,
	input_sdl2_IsDeviceEnabled
};
