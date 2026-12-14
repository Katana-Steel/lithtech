#include "bdefs.h"

#include "timemgr.h"
#include "clientmgr.h"
#include "sysdebugging.h"
#include "render.h"

#include <unistd.h>
#include <sys/time.h>
#include <sys/resource.h>
#include <iostream>
#include <vector>
#include <SDL_syswm.h>
#include <csignal>
#include <dlfcn.h>
#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#include <algorithm>
#include "web_al.h"
#include "web_input.h"
#include "consolecommands.h"
#endif
#ifndef __EMSCRIPTEN__
#include <execinfo.h>
#include <cerrno>
#include <cstring>
#include <thread>
#ifdef __APPLE__
#include <mach/mach.h>
#include <sys/ucontext.h>
#else
#include <ucontext.h>
#endif
#endif

//holder for command line argument mgr interface.
#include "icommandlineargs.h"
static ICommandLineArgs *command_line_args;
define_holder(ICommandLineArgs, command_line_args);

extern char g_SSFile[];
extern LTBOOL g_bNullRender;
extern int32 g_CV_CursorCenter;
extern int32 g_nConsoleLines;
extern LTBOOL g_bConsoleEnable;
extern int32 g_bShowRunningTime;
extern LTBOOL g_CV_HighPriority;
extern int32 g_CV_PlayDemoReps;
extern int32 g_CV_NoDefaultEngineRez;

int32 g_CurRunIteration=0;

ClientGlob g_ClientGlob;
uint32 g_EngineStartMS;

static bool StartClient(ClientGlob *pGlob)
{
    pGlob->m_bHost = command_line_args->FindArgDash("host") != NULL;
    pGlob->m_pWorldName = command_line_args->FindArgDash("world");

#ifdef USE_ABSTRACT_SOUND_INTERFACES

    //  =======================================================================

    const char* pcSoundDriverName = command_line_args->FindArg(SOUND_DRIVER_NAME_ARG);
    if (pcSoundDriverName != LTNULL) {
        for (int i = 0; i < SOUND_DRIVER_NAME_LEN && pcSoundDriverName[ i ] != 0; i++) {
            pGlob->m_acSoundDriverName[ i ] = pcSoundDriverName[ i ];
        }
    }
    else {
        pGlob->m_acSoundDriverName[0] = 0;
    }

    //  =======================================================================

#endif  // USE_ABSTRACT_SOUND_INTERFACES

    std::vector<const char*> resTree{};
    resTree.reserve(MAX_RESTREES);
    // Add the default engine resource...
    if (!g_CV_NoDefaultEngineRez)
    {
        resTree.push_back("engine.rez");
    }

    resTree.push_back("game.rez");
    resTree.push_back("game2.rez");
    resTree.push_back("sound.rez");

    // The file manager searches the last tree first, so a "-rez" archive overrides the default archives.
    for (uint32 i = 0; i + 1 < command_line_args->Argc() && resTree.size() < MAX_RESTREES; i++)
    {
        if (strcasecmp(command_line_args->Argv(i), "-rez") == 0)
        {
            resTree.push_back(command_line_args->Argv(++i));
        }
    }

    if (command_line_args->FindArgDash("noinput"))
    {
        pGlob->m_bInputEnabled = false;
    }

	//the configuration files that we need to load (they are loaded in order, so the later in
	//the lists override the earlier in the lists)
    static const uint32 knMaxConfigFiles = 16;
    std::vector<const char*> pszConfigFiles{};
    pszConfigFiles.reserve(knMaxConfigFiles);

	//see what the name of the autoexec configuration file is
    const char* pszAutoExecFileName = command_line_args->FindArgDash("config");
    pszConfigFiles.push_back( (pszAutoExecFileName) ? pszAutoExecFileName : "autoexec.cfg");

	//see what the name of the display configuration file is
    const char* pszDisplayFileName = command_line_args->FindArgDash("display");
    pszConfigFiles.push_back( (pszDisplayFileName) ? pszDisplayFileName : "display.cfg");

    uint32 initStartTime = timeGetTime();
    if (g_pClientMgr->Init(resTree.data(), resTree.size(), pszConfigFiles.size(), pszConfigFiles.data()) != LT_OK) {
        return false;
    }

    char strVersion[50];
    memset(strVersion,0,sizeof(strVersion));

    g_pClientMgr->m_VersionInfo.GetString(strVersion, sizeof(strVersion));
    DebugOut("LithTech build %s initialized in %.2f seconds.\n",
        strVersion, (float)(timeGetTime() - initStartTime) / 1000.0f);


    return true;
}

// Runs one iteration of the main loop. Returns false when the client must stop.
static bool RunFrame(ClientGlob *pGlob, bool &bPrevHighPriority)
{
    if (g_pClientMgr->Update() != LT_OK)
        return false;

    // Give our process high priority?
    if (g_CV_HighPriority != bPrevHighPriority) {
        if (g_CV_HighPriority) {
            dsi_PrintToConsole("Setting process to high priority");
            setpriority(PRIO_PROCESS, 0, -10);
        }
        else {
            dsi_PrintToConsole("Setting process to normal priority");
            setpriority(PRIO_PROCESS, 0, 0);
        }
    }

    if (g_bShowRunningTime) {
        dsi_PrintToConsole("Running for %.1f seconds", (float)(SDL_GetTicks() - g_EngineStartMS) / 1000.0f);
    }

#ifndef __EMSCRIPTEN__
    // A VNC client sends absolute positions. A warp to the window center
    // makes each move count from the center, and XInput2 relative mode
    // gets no motion from XTEST. So use the plain motion deltas.
    static const bool bAbsoluteMouse = getenv("LT_MOUSE_ABSOLUTE") != nullptr;
    // Retail centers the cursor only while its window has the focus.
    // Without this test, a window behind the others takes the cursor of the desktop.
    const bool bHasFocus = (SDL_GetWindowFlags(pGlob->m_window) & SDL_WINDOW_INPUT_FOCUS) != 0;
    SDL_Rect wndRect;
    if (g_CV_CursorCenter && bHasFocus && !g_ClientGlob.m_bLostFocus && !bAbsoluteMouse) {
        SDL_GetWindowSize(pGlob->m_window, &wndRect.w,&wndRect.h);
        SDL_GetWindowPosition(pGlob->m_window, &wndRect.x,&wndRect.y);
        SDL_WarpMouseInWindow(pGlob->m_window, wndRect.w/2, wndRect.h/2);
        SDL_SetRelativeMouseMode(SDL_TRUE);
    }
    else
    {
        SDL_SetRelativeMouseMode(SDL_FALSE);
    }
#endif
    return true;
}

static int EndClientApp(ClientGlob *pGlob, bool bOutOfMemory)
{
    if (pGlob->m_ExitMessage[0]) {
        r_TermRender(2, true);
        std::cout << pGlob->m_ExitMessage << '\n';
    }
    pGlob->m_bProcessWindowMessages = LTFALSE;

    g_pClientMgr->Term();
    delete g_pClientMgr;
    g_pClientMgr = nullptr;

    if(pGlob->m_window) {
        SDL_DestroyWindow(pGlob->m_window);
    }

    if (bOutOfMemory) {
        std::cout << "Error: Out Of Memory\n";
    }

    return 0;
}

#ifdef __EMSCRIPTEN__
static void WebFrame()
{
    static bool s_bPrevHighPriority = false;
    static uint32 s_nFrames = 0;
    static uint32 s_nFramesAtReport = 0;
    static uint32 s_ReportMS = timeGetTime();
    static std::vector<double> s_WorkMS, s_GapMS;
    static double s_PrevStart = 0;

    const double start = emscripten_get_now();
    if (s_PrevStart > 0)
        s_GapMS.push_back(start - s_PrevStart);
    s_PrevStart = start;
    web_input_pump(g_Render.m_Width, g_Render.m_Height, g_CV_CursorCenter && !g_ClientGlob.m_bLostFocus);
    for (std::string command; web_take_console_command(command);)
    {
        printf("web: console command from the test hook: %s\n", command.c_str());
        c_CommandHandler(command.c_str());
    }
    const bool bRunning = RunFrame(&g_ClientGlob, s_bPrevHighPriority);
    web_al_flush();
    if (bRunning)
    {
        s_WorkMS.push_back(emscripten_get_now() - start);
        ++s_nFrames;
        uint32 nowMS = timeGetTime();
        if (nowMS - s_ReportMS >= 10000)
        {
            printf("frame loop: %u frames, %.1f fps over the last %.1f s, %.1f s since start\n", s_nFrames,
                (s_nFrames - s_nFramesAtReport) * 1000.0f / (nowMS - s_ReportMS), (nowMS - s_ReportMS) / 1000.0f,
                (nowMS - g_EngineStartMS) / 1000.0f);
            // Work is the CPU time of one frame in the Worker. Gap is the time from one frame start to the next.
            auto pct = [](std::vector<double> &v, double p) {
                if (v.empty())
                    return 0.0;
                std::sort(v.begin(), v.end());
                return v[std::min(v.size() - 1, (size_t)(p * v.size()))];
            };
            printf("frame time: work median %.2f ms p95 %.2f ms max %.2f ms, gap median %.2f ms p95 %.2f ms max %.2f ms\n",
                pct(s_WorkMS, 0.5), pct(s_WorkMS, 0.95), pct(s_WorkMS, 1.0), pct(s_GapMS, 0.5), pct(s_GapMS, 0.95),
                pct(s_GapMS, 1.0));
            s_WorkMS.clear();
            s_GapMS.clear();
            s_nFramesAtReport = s_nFrames;
            s_ReportMS = nowMS;
        }
        return;
    }

    emscripten_cancel_main_loop();
    EndClientApp(&g_ClientGlob, false);
    SDL_Quit();
    emscripten_force_exit(0);
}
#endif

int RunClientApp()
{
    //should set AllocHook here, maybe?

    ClientGlob *pGlob = &g_ClientGlob;
    memset(pGlob, 0, sizeof(*pGlob));
	pGlob->m_bConsoleEnabled = true;
    pGlob->m_bInputEnabled = true;

    if (command_line_args->FindArgDash("DebugStructBanks")) {
        g_bDebugStructBanks = LTTRUE;
    }

    // todo check/set outOfMemory breakpoint

    const char *pArg = command_line_args->FindArgDash("workingdir");
    // if chdir fails it returns non-zero making the expression true
    if (pArg && chdir(pArg)) {
        return -1;
    }

    int status = dsi_Init();
    if(status != 0) {
        if(status == 1) {
            std::cout << "ERROR: unable to load ltmsg\n";
        } else {
            std::cout << "ERROR: unable to initialize LithTech Engine\n";
        }
        dsi_Term();
        return -1;
    }

    // initialize ClientMgr
    cm_Init();
    pGlob->m_bClientActive = true;

    pGlob->m_WndCaption = command_line_args->FindArgDash("windowtitle");
    if(pGlob->m_WndCaption == nullptr){
        pGlob->m_WndCaption = "LithTech";
    }

    pGlob->m_bBreakOnError = command_line_args->FindArgDash("breakonerror") != NULL;

#ifdef __EMSCRIPTEN__
    // No SDL window in the browser build: the renderer gets its surface from the page.
    pGlob->m_window = nullptr;
#else
    SDL_Rect screenRect;
    SDL_GetDisplayBounds(0, &screenRect);

	pGlob->m_window = SDL_CreateWindow(pGlob->m_WndCaption, SDL_WINDOWPOS_UNDEFINED,
		SDL_WINDOWPOS_UNDEFINED, 640, 480, SDL_WINDOW_OPENGL);
    if(!pGlob->m_window){
        std::cout << "Can't setup minimal SDL2 window\n" << SDL_GetError() << '\n';

        g_pClientMgr->Term();
        delete g_pClientMgr;
        g_pClientMgr = nullptr;

        dsi_Term();
        return -1;
    }
	SDL_SysWMinfo info;
	SDL_VERSION(&info.version);
	SDL_GetWindowWMInfo(pGlob->m_window, &info);
#endif

    if(StartClient(pGlob)) {
        if (getenv("LT_MOUSE_ABSOLUTE")) {
            dsi_PrintToConsole("LT_MOUSE_ABSOLUTE: no relative mouse mode and no cursor warp");
        }
        pGlob->m_bProcessWindowMessages = true;
#ifdef __EMSCRIPTEN__
        // The browser presents a frame only when control returns to the event loop.
        // simulate_infinite_loop unwinds the stack here: RunClientApp does not return.
        emscripten_set_main_loop(WebFrame, 0, true);
#else
        bool bPrevHighPriority = false;
        while (RunFrame(pGlob, bPrevHighPriority))
        {
        }
#endif
    }

    return EndClientApp(pGlob, false);
}

bool SetupArgs(int argc, char *argv[])
{
    command_line_args->Init(argc, argv);

    return true;
}

#ifndef __EMSCRIPTEN__
// Raises sig with the default action. Under Rosetta the raised signal can get lost,
// so abort() then writes the core.
static void EndAfterCrash(int sig)
{
    sigset_t set;
    sigemptyset(&set);
    sigaddset(&set, sig);
    sigaddset(&set, SIGABRT);
    signal(sig, SIG_DFL);
    signal(SIGABRT, SIG_DFL);
    pthread_sigmask(SIG_UNBLOCK, &set, nullptr);
    raise(sig);
    abort();
}

// LT_DEBUG_CRASH=1 prints the faulting address and the stack of a fatal signal once.
static void PrintCrash(int sig, siginfo_t *info, void *context)
{
    static volatile sig_atomic_t s_bCrashed = 0;
    if (s_bCrashed)
        _exit(128 + sig);
    s_bCrashed = 1;

    void *pc = nullptr;
#if defined(__APPLE__) && defined(__aarch64__)
    pc = reinterpret_cast<void *>(static_cast<ucontext_t *>(context)->uc_mcontext->__ss.__pc);
#elif defined(__x86_64__)
    pc = reinterpret_cast<void *>(static_cast<ucontext_t *>(context)->uc_mcontext.gregs[REG_RIP]);
#elif defined(__aarch64__)
    pc = reinterpret_cast<void *>(static_cast<ucontext_t *>(context)->uc_mcontext.pc);
#endif
    Dl_info where = {};
    dladdr(pc, &where);
    fprintf(stderr, "LTCRASH signal=%d addr=%p pc=%s+%#lx\n", sig, info->si_addr,
            where.dli_fname ? where.dli_fname : "?",
            static_cast<unsigned long>(static_cast<char *>(pc) - static_cast<char *>(where.dli_fbase)));
    void *frames[64];
    backtrace_symbols_fd(frames, backtrace(frames, 64), 2);

    // After a real fault, return with the default action set. The instruction faults again,
    // and the core then holds the faulting stack. A sent signal does not repeat, so raise it.
    if (info->si_code > 0 && sig != SIGABRT)
    {
        signal(sig, SIG_DFL);
        return;
    }
    EndAfterCrash(sig);
}

#endif

#ifndef __EMSCRIPTEN__
static void WriteStderr(const char *text)
{
    ssize_t written = write(2, text, strlen(text));
    (void)written;
}

// A test run (LT_TESTBOT) must not leave a crash report or a system dialog: the handler writes
// the CRASH line and the stack to the game log, then ends the process without a core.
static void EndTestRunCrash(int sig, siginfo_t *info, void *)
{
    static volatile sig_atomic_t s_bCrashed = 0;
    if (s_bCrashed)
        _exit(128 + sig);
    s_bCrashed = 1;
    char line[160];
    snprintf(line, sizeof(line), "CRASH %s (signal %d) at address %p\n", strsignal(sig), sig, info ? info->si_addr : nullptr);
    WriteStderr(line);
    void *frames[64];
    backtrace_symbols_fd(frames, backtrace(frames, 64), 2);
    _exit(128 + sig);
}

static bool InstallTestRunCrashHandler()
{
    if (!getenv("LT_TESTBOT"))
        return false;
#ifdef __APPLE__
    // Without a task handler, the kernel sends a crash to the host handler (ReportCrash): the signal handlers
    // below catch it first. Clear the task handlers too, so that no task handler gets the crash.
    task_set_exception_ports(mach_task_self(), EXC_MASK_BAD_ACCESS | EXC_MASK_BAD_INSTRUCTION | EXC_MASK_ARITHMETIC | EXC_MASK_CRASH,
                             MACH_PORT_NULL, EXCEPTION_DEFAULT, THREAD_STATE_NONE);
#else
    if (getenv("LT_DEBUG_CRASH"))
        return false;
#endif
    // The handler runs on its own stack: a stack overflow must also write the CRASH line.
    static char s_altStack[1 << 16];
    stack_t altStack = {};
    altStack.ss_sp = s_altStack;
    altStack.ss_size = sizeof(s_altStack);
    sigaltstack(&altStack, nullptr);
    void *warmup[1];
    backtrace(warmup, 1);

    struct sigaction action = {};
    action.sa_sigaction = EndTestRunCrash;
    action.sa_flags = SA_SIGINFO | SA_ONSTACK;
    for (int sig : {SIGSEGV, SIGBUS, SIGFPE, SIGILL, SIGABRT, SIGTRAP})
        sigaction(sig, &action, nullptr);
    WriteStderr("LTOWNER test run: crashes go to this log, without a crash report\n");
    return true;
}

// A test run must not outlive its owners: the agent and the driver that started it. LT_OWNER_PID
// lists their PIDs ("123,456"). Without it, the owner is the parent at the start. When one owner
// is gone, the game quits at once, without a save.
static void StartOwnerWatchdog()
{
    const char *ownerEnv = getenv("LT_OWNER_PID");
    if (!ownerEnv && !getenv("LT_TESTBOT"))
        return;
    std::vector<pid_t> owners;
    if (ownerEnv)
    {
        for (const char *p = ownerEnv; *p;)
        {
            char *end = nullptr;
            const long pid = strtol(p, &end, 10);
            if (end == p)
                break;
            if (pid > 1)
                owners.push_back(static_cast<pid_t>(pid));
            p = *end ? end + 1 : end;
        }
    }
    else if (getppid() > 1)
        owners.push_back(getppid());
    std::string text = "LTOWNER watch owner pids";
    for (pid_t pid : owners)
        text += " " + std::to_string(pid);
    if (owners.empty())
        text = std::string("LTOWNER no owner to watch (LT_OWNER_PID ") + (ownerEnv ? ownerEnv : "unset") + ", parent " + std::to_string(getppid()) + ")";
    WriteStderr((text + "\n").c_str());
    if (owners.empty())
        return;
    std::thread([owners]() {
        for (;;)
        {
            for (pid_t pid : owners)
            {
                if (kill(pid, 0) == 0 || errno != ESRCH)
                    continue;
                char gone[128];
                snprintf(gone, sizeof(gone), "LTOWNER owner pid %d is gone: quit\n", static_cast<int>(pid));
                WriteStderr(gone);
                _exit(3);
            }
            sleep(1);
        }
    }).detach();
}
#endif

static void InstallCrashHandler()
{
#ifndef __EMSCRIPTEN__
    StartOwnerWatchdog();
    if (InstallTestRunCrashHandler() || !getenv("LT_DEBUG_CRASH"))
        return;
    struct sigaction action = {};
    action.sa_sigaction = PrintCrash;
    action.sa_flags = SA_SIGINFO | SA_RESETHAND;
    for (int sig : {SIGSEGV, SIGBUS, SIGFPE, SIGILL, SIGABRT})
        sigaction(sig, &action, nullptr);
#endif
}

#if defined(LT_D3D9_GLES) && !defined(__EMSCRIPTEN__)
extern "C" void d3dgl_ConfigureSDL();
#endif

int main(int p1, char *p2[])
{
#ifdef __EMSCRIPTEN__
    // The engine runs in Node or in a Worker, without a DOM. SDL video, audio and joystick need one.
    SDL_Init(SDL_INIT_TIMER | SDL_INIT_EVENTS);
    web_input_init();
#else
	SDL_Init(SDL_INIT_EVERYTHING);
#ifdef LT_D3D9_GLES
	d3dgl_ConfigureSDL();
#endif
#endif
    InstallCrashHandler();
    LTMemInit();

    g_EngineStartMS = timeGetTime();
    if(! SetupArgs(p1, p2) )
    {
        return -1;
    }
    int ret = RunClientApp();
    if (g_CV_PlayDemoReps > 1)
    {
        g_CurRunIteration++;
        while(g_CV_PlayDemoReps > g_CurRunIteration)
        {
            g_CurRunIteration++;
            ret = RunClientApp();
        }

    }

    SDL_Quit();
    return ret;
}
