
// This module implements all the dsi_interface functions.

#ifdef __EMSCRIPTEN__
#include <dlfcn.h>
#endif
#include <cstdarg>
#include <iostream>

#include "SDL_timer.h"
#include "bdefs.h"
#include "render.h"
#include "stdlterror.h"
#include "stringmgr.h"
#include "sysfile.h"
#include "de_objects.h"
#include "servermgr.h"
#include "classbind.h"
#include "bindmgr.h"
#include "console.h"
#include "linuxdsys.h"
#include "clientmgr.h"

//server file mgr.
#include "server_filemgr.h"
static IServerFileMgr *server_filemgr;
define_holder(IServerFileMgr, server_filemgr);

//IClientFileMgr
#include "client_filemgr.h"
static IClientFileMgr *client_file_mgr;
define_holder(IClientFileMgr, client_file_mgr);

//IClientShell game client shell object.
#include "iclientshell.h"
static IClientShell *i_client_shell;
define_holder(IClientShell, i_client_shell);

//IInstanceHandleClient
static IInstanceHandleClient *instance_handle_client;
define_holder(IInstanceHandleClient, instance_handle_client);


void dsi_OnReturnError(int err)
{
}

static LTBOOL dsi_LoadResourceModule()
{
return LTTRUE;      // DAN - temporary
}

static void dsi_UnloadResourceModule()
{
}


namespace
{
    struct ErrorFormat
    {
        LTRESULT    dResult;
        const char *pFormat;
    };

    // The English strings of runtime/winbuild/ltmsg/Lang/EN/ltmsg.rc, with printf arguments.
    const ErrorFormat g_ErrorFormats[] =
    {
        { LT_SERVERERROR,             "Server error: %s." },
        { LT_ERRORLOADINGRENDERDLL,   "Error loading render DLL %s." },
        { LT_MISSINGWORLDMODEL,       "Missing WorldModel: %s." },
        { LT_CANTLOADGAMERESOURCES,   "Can't load game resources in %s." },
        { LT_CANTINITIALIZEINPUT,     "Can't initialize input." },
        { LT_MISSINGSHELLDLL,         "Missing shell library %s." },
        { LT_INVALIDSHELLDLL,         "Invalid shell library %s." },
        { LT_INVALIDSHELLDLLVERSION,  "Invalid shell library version for %s. Library version is %d, current version is %d." },
        { LT_CANTCREATECLIENTSHELL,   "Can't create client shell." },
        { LT_UNABLETOINITSOUND,       "Unable to initialize sound system." },
        { LT_MISSINGWORLDFILE,        "Missing world file %s." },
        { LT_INVALIDWORLDFILE,        "%s is an invalid world file." },
        { LT_INVALIDSERVERPACKET,     "Got an invalid server packet." },
        { LT_MISSINGSPRITEFILE,       "Missing sprite file %s." },
        { LT_INVALIDSPRITEFILE,       "%s is an invalid sprite file." },
        { LT_MISSINGMODELFILE,        "Missing model file %s." },
        { LT_INVALIDMODELFILE,        "%s is an invalid model file." },
        { LT_UNABLETORESTOREVIDEO,    "Unable to restore video mode." },
        { LT_MISSINGCLASS,            "Missing class: %s." },
        { LT_CANTCREATESERVERSHELL,   "Unable to create server shell." },
        { LT_INVALIDOBJECTDLLVERSION, "Object library %s is an invalid version (%d). Current version is %d." },
        { LT_ERRORINITTINGNETDRIVER,  "Unable to initialize network driver %s." },
        { LT_USERCANCELED,            "User canceled." },
        { LT_CANTRESTOREOBJECT,       "Unable to restore object (class %s)." },
        { LT_NOGAMERESOURCES,         "No game resources specified." },
        { LT_ERRORCOPYINGFILE,        "Error copying file %s." },
        { LT_INVALIDNETVERSION,       "Network protocol version mismatch - your version: %d, server's version: %d." },
    };
}

// Writes the text of dResult into pMsg. The arguments in marker must match the format of the code.
LTRESULT dsi_SetupMessage(char *pMsg, int maxMsgLen, LTRESULT dResult, va_list marker)
{
    if (!pMsg || maxMsgLen <= 0)
        return LT_ERROR;

    LTRESULT resultCode = dResult & ~(ERROR_DISCONNECT | ERROR_SHUTDOWN);
    const char *pFormat = nullptr;
    for (const ErrorFormat &entry : g_ErrorFormats)
    {
        if (entry.dResult == resultCode)
        {
            pFormat = entry.pFormat;
            break;
        }
    }

    if (pFormat)
        vsnprintf(pMsg, maxMsgLen, pFormat, marker);
    else
        snprintf(pMsg, maxMsgLen, "Internal LithTech error: %u.", (unsigned)resultCode);

    std::cerr << "Error : " << pMsg << '\n';
    return LT_OK;
}


int dsi_Init()
{
	dm_Init();	// Memory manager.
	str_Init();	// String manager.
	df_Init();	// File manager.
//	obj_Init();	// Object manager.
//	packet_Init();
return 0;      // DAN - temporary
}

void dsi_Term()
{
//	packet_Term();
//	obj_Term();
	df_Term();
	str_Term();
	dm_Term();
	return;
}

void* dsi_GetResourceModule()
{
return NULL;      // DAN - temporary
}

LTRESULT _GetOrCopyFile(char *pTempPath, char *pFilename, char *pOutName, int outNameLen)
{
    return LTTRUE;      // DAN - temporary
}


LTRESULT dsi_LoadServerObjects(CClassMgr *pInfo)
{
	const char* pGameServerObjectName = "./libObject.lto";

    //load the GameServer shared object
    int version;
    int status = cb_LoadModule(pGameServerObjectName, false, pInfo->m_ClassModule, &version);

    //check for errors.
    if (status == CB_CANTFINDMODULE)
	{
        return LT_INVALIDOBJECTDLL;
    }
    else if (status == CB_NOTCLASSMODULE)
	{
        return LT_INVALIDOBJECTDLL;
    }
    else if (status == CB_VERSIONMISMATCH)
	{
		return LT_INVALIDOBJECTDLLVERSION;
	}

/*
	    // Get sres.dll.
	bFileCopied = false;
    if ((GetOrCopyFile("sres.dll", fileName, sizeof(fileName),bFileCopied) != LT_OK)
        || (bm_BindModule(fileName, bFileCopied, pClassMgr->m_hServerResourceModule) != BIND_NOERROR))
    {
		cb_UnloadModule( pClassMgr->m_ClassModule );

        sm_SetupError(LT_ERRORCOPYINGFILE, "sres.dll");
        RETURN_ERROR_PARAM(1, LoadServerObjects, LT_ERRORCOPYINGFILE, "sres.dll");
    }

    //let the dll know it's instance handle.
    if (instance_handle_server != NULL)
	{
        instance_handle_server->SetInstanceHandle( pClassMgr->m_ClassModule.m_hModule );
    }
*/

	//cb_LoadModule(fileName, false, pInfo->m_ClassModule, &version);

	/*
	pInfo->m_hShellModule = (ShellModule*)malloc(sizeof(ShellModule));
	pInfo->m_hShellModule->m_hModule = NULL;
	pInfo->m_CreateShellFn =
		pInfo->m_hShellModule->m_CreateFn = (CreateShellFn) CreateServerShell;
	pInfo->m_DeleteShellFn =
		pInfo->m_hShellModule->m_DeleteFn = (DeleteShellFn) DeleteServerShell;
	*/

	return LT_OK;
}

void dsi_Sleep(uint32 ms)
{
// Several possible implementations:
// poll (requires sys/poll.h)
//	poll(NULL, 0, ms);
// select (requires sys/time.h, sys/types.h, unistd.h)
//	timeval timeout;
//	timeout.tv_sec = 0;
//	timeout.tv_usec = ms*1000;
//	select(0, NULL, NULL, NULL, &timeout);
// SIGALRM (requires sys/time.h, unistd.h)
//	itimerval timerconfig;
//	memset(&timerconfig, 0, sizeof(timerconfig));
//	timerconfig.it_value.tv_usec = ms*1000;
//	setitimer(ITIMER_REAL, &timerconfig, NULL);
//	pause();

// the simplest implementation using sdl2:
    SDL_Delay(ms);
}

void dsi_ServerSleep(uint32 ms)
{ dsi_Sleep(ms); }

extern int32 g_ScreenWidth, g_ScreenHeight;	// Console variables.

static void dsi_GetDLLModes(const char *pDLLName, RMode **pMyList)
{
	RMode *pMyMode;
	RMode *pListHead, *pCur;

	pListHead = rdll_GetSupportedModes();

	// Copy the mode list.
	pCur = pListHead;
	while (pCur)
	{
		LT_MEM_TRACK_ALLOC(pMyMode = (RMode*)dalloc(sizeof(RMode)),LT_MEM_TYPE_MISC);
		memcpy(pMyMode, pCur, sizeof(RMode));

		pMyMode->m_pNext = *pMyList;
		*pMyList = pMyMode;

		pCur = pCur->m_pNext;
	}

	rdll_FreeModeList(pListHead);
}


RMode* dsi_GetRenderModes()
{
	RMode *pList = LTNULL;
	dsi_GetDLLModes("integrated", &pList);
	return pList;
}

void dsi_RelinquishRenderModes(RMode *pMode)
{
    RMode *pCur = pMode;
    RMode *pNext = nullptr;
    while (pCur)
    {
        pNext = pCur->m_pNext;
        dfree(pCur);
        pCur = pNext;
    }
}

LTRESULT dsi_GetRenderMode(RMode *pMode)
{
    pMode->m_BitDepth = 32;
    pMode->m_Width = g_ScreenWidth;
    pMode->m_Height = g_ScreenHeight;
    pMode->m_Description[0] = 0;
    pMode->m_InternalName[0] = 0;
    pMode->m_bHWTnL = true;
    pMode->m_pNext = nullptr;
    return LT_OK;
}

static LTRESULT dsi_SetupMessageArgs(char *pMsg, int maxMsgLen, LTRESULT dResult, ...)
{
    va_list marker;
    va_start(marker, dResult);
    LTRESULT result = dsi_SetupMessage(pMsg, maxMsgLen, dResult, marker);
    va_end(marker);
    return result;
}

LTRESULT dsi_SetRenderMode(RMode *pMode, const char *pName)
{
    RMode currentMode;
    char message[256];

    if (r_TermRender(1, false) != LT_OK) {
        dsi_SetupMessageArgs(message, sizeof(message)-1, LT_UNABLETORESTOREVIDEO);
        dsi_OnClientShutdown(message);
        RETURN_ERROR(0, SetRenderMode, LT_UNABLETORESTOREVIDEO);
    }

    memcpy(&currentMode, &g_RMode, sizeof(RMode));

    //Done to prevent DXVK from hanging
    SDL_Delay(100);

    // Try to set the new mode.
    if (r_InitRender(pMode, pName) != LT_OK) {
        // Ok, try to restore the old mode.
        if (r_InitRender(&currentMode, pName) != LT_OK) {
            //dsi_SetupMessage(message, sizeof(message)-1, LT_UNABLETORESTOREVIDEO, LTNULL);
            //dsi_OnClientShutdown(message);
            RETURN_ERROR(0, SetRenderMode, LT_UNABLETORESTOREVIDEO);
        }

        RETURN_ERROR(1, SetRenderMode, LT_KEPTSAMEMODE);
    }

    g_ClientGlob.m_bRendererShutdown = false;
    return LT_OK;
}

LTRESULT dsi_ShutdownRender(uint32 flags)
{
return LT_OK;      // DAN - temporary
}

LTRESULT _GetOrCopyClientFile(char *pTempPath, const char *pFilename, char *pOutName, int outNameLen)
{
    std::string fname{"./"};
    fname += pFilename;
    if(fname.length() < outNameLen)
        memcpy(pOutName, fname.c_str(), fname.length());
    return LTTRUE;      // DAN - temporary
}

LTRESULT GetOrCopyClientFile(const char *pFilename, char *pOutName, int outNameLen, bool &bFileCopied)
{
    bFileCopied = false;
    char pTempPath[_MAX_PATH*2] = {'/','t', 'm', 'p', '/', 0};
    return _GetOrCopyClientFile(pTempPath, pFilename, pOutName, outNameLen);
}

LTRESULT dsi_InitClientShellDE()
{
	g_pClientMgr->m_hShellModule = nullptr;
	g_pClientMgr->m_hClientResourceModule = nullptr;
    char filename[MAX_PATH];
    memset(filename, 0, MAX_PATH);

    const char* clientlib = "libCShell.so";
    const char* reslib = "libCRes.so";
    bool copied;
    LTRESULT dResult = GetOrCopyClientFile(clientlib, filename, MAX_PATH, copied);
    if (dResult != LTTRUE) {
        g_pClientMgr->SetupError(LT_ERRORCOPYINGFILE, clientlib);
        RETURN_ERROR_PARAM(1, InitClientShellDE, LT_ERRORCOPYINGFILE, clientlib);
    }

    auto status = bm_BindModule(filename, copied, g_pClientMgr->m_hShellModule);
    if (status == BIND_CANTFINDMODULE) {
        g_pClientMgr->SetupError(LT_MISSINGSHELLDLL, clientlib);
        RETURN_ERROR(1, InitClientShellDE, LT_MISSINGSHELLDLL);
    }

	// have the user's cshell and the clientMgr exchange info
    if (i_client_shell == nullptr )
    {
        g_pClientMgr->SetupError(LT_INVALIDSHELLDLL, clientlib);
        RETURN_ERROR_PARAM(1, InitClientShellDE, LT_INVALIDSHELLDLL, clientlib);
	}

#ifdef __EMSCRIPTEN__
    // The browser build links CRes into the engine. dlsym on the engine handle finds LoadString.
    g_pClientMgr->m_hClientResourceModule = bm_CreateHandleBinding("", dlopen(nullptr, RTLD_NOW));
    if (instance_handle_client != nullptr) {
        instance_handle_client->SetInstanceHandle(g_pClientMgr->m_hShellModule);
    }
    return LT_OK;
#endif

    copied = false;
    memset(filename, 0, MAX_PATH);
    dResult = GetOrCopyClientFile( reslib, filename, MAX_PATH, copied );
    if (dResult != LTTRUE)
	{
        g_pClientMgr->SetupError(LT_ERRORCOPYINGFILE, reslib);
        RETURN_ERROR_PARAM(1, InitClientShellDE, LT_ERRORCOPYINGFILE, reslib);
    }

    //load the DLL.
    status = bm_BindModule(filename, copied, g_pClientMgr->m_hClientResourceModule);

    //check if it was loaded.
    if (status == BIND_CANTFINDMODULE) {
        //unload the loaded cshell
        bm_UnbindModule(g_pClientMgr->m_hShellModule);
        g_pClientMgr->m_hShellModule = nullptr;

        g_pClientMgr->SetupError(LT_INVALIDSHELLDLL, reslib);
        RETURN_ERROR_PARAM(1, InitClientShellDE, LT_INVALIDSHELLDLL, reslib);
    }

    if (instance_handle_client != nullptr) {
        instance_handle_client->SetInstanceHandle(g_pClientMgr->m_hShellModule);
    }

	return LT_OK;
}

void dsi_OnMemoryFailure()
{
}

// Client-only functions.
void dsi_ClientSleep(uint32 ms)
{
	dsi_ServerSleep(ms);
}

LTBOOL dsi_IsInputEnabled()
{
return LTTRUE;      // DAN - temporary
}

uint16 dsi_NumKeyDowns()
{
return 0;      // DAN - temporary
}

uint16 dsi_NumKeyUps()
{
return 0;     // DAN - temporary
}

uint32 dsi_GetKeyDown(uint32 i)
{
return 0;     // DAN - temporary
}

uint32 dsi_GetKeyDownRep(uint32 i)
{
return 0;     // DAN - temporary
}

uint32 dsi_GetKeyUp(uint32 i)
{
return 0;     // DAN - temporary
}

int dsi_GetSDLDown(uint32 i)
{
	return g_ClientGlob.m_SDLDowns[i];
}

int dsi_GetSDLUp(uint32 i)
{
	return g_ClientGlob.m_SDLUps[i];
}

void dsi_ClearKeyDowns()
{
	size_t i;
	g_ClientGlob.m_nKeyDowns=0;
	for (i = 0; i < SDL_NUM_SCANCODES; i++)
	{
		g_ClientGlob.m_SDLDowns[i] = 0;
	}
}

void dsi_ClearKeyUps()
{
	size_t i;
	g_ClientGlob.m_nKeyUps=0;
	for (i = 0; i < SDL_NUM_SCANCODES; i++)
	{
		g_ClientGlob.m_SDLUps[i] = 0;
	}
}

void dsi_ClearKeyMessages()
{
}

LTBOOL dsi_IsConsoleUp()
{
    return LTFALSE;
}

void dsi_SetConsoleUp(LTBOOL bUp)
{
}

LTBOOL dsi_IsClientActive()
{
	return 1;
}

void dsi_OnClientShutdown(const char *pMsg )
{
    if(pMsg == nullptr || pMsg[0] == '\0')
        return;
    ClientGlob *pGlob = &g_ClientGlob;
    strncpy(pGlob->m_ExitMessage, pMsg, sizeof(pGlob->m_ExitMessage));
    pGlob->m_ExitMessage[sizeof(pGlob->m_ExitMessage)-1] = '\0';
}

char* dsi_GetDefaultWorld()
{
return NULL;     // DAN - temporary
}


#include "server_interface.h"

extern CServerMgr *g_pServerMgr;

bool dsi_IsConsoleEnabled()
{
    return g_ClientGlob.m_bConsoleEnabled; // RKJ STUB temporary
}

void dsi_PrintToConsole(const char *pMsg, ...) {
    va_list marker;
    char msg[1000];

    va_start(marker, pMsg);
    vsnprintf(msg, 999, pMsg, marker);
    va_end(marker);

    if (g_pServerMgr && g_pServerMgr->m_pServerAppHandler) {
        g_pServerMgr->m_pServerAppHandler->ConsoleOutputFn(msg);
    }
#ifdef DE_CLIENT_COMPILE
    else {
        // The local server of a client has no server app, so its messages go to the client console.
        con_PrintString(CONRGB(255,255,0), 0, msg);
    }
#endif
}

void* dsi_GetInstanceHandle()
{
return NULL;     // DAN - temporary
}

void* dsi_GetMainWindow()
{
    return (void*)g_ClientGlob.m_window;
}

LTRESULT dsi_DoErrorMessage(const char *pMessage)
{
    if (!g_Render.m_bInitted)
        dsi_MessageBox(pMessage, g_ClientGlob.m_WndCaption);
    return LT_OK;
}

void dsi_MessageBox(const char *pMessage, const char *pTitle)
{
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR,
    pTitle, pMessage, g_ClientGlob.m_window);

}

LTRESULT dsi_GetVersionInfo(LTVersionInfo &info)
{
	// the current linux version
	info.m_MajorVersion = 0;
	info.m_MinorVersion = 1;
	return LT_OK;
}
