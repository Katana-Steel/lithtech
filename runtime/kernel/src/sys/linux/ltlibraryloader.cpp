// *********************************************************************** //
//
// MODULE  : linux_ltlibraryloader.cpp
//
// PURPOSE : Linux implementation of LTLibraryLoader.
//
// CREATED : 05/21/04
//
// (c) 2004 Monolith Productions, Inc.  All Rights Reserved
//
// *********************************************************************** //

#include <iostream>
#include <dlfcn.h>
#include <stddef.h>
#include "syslibraryloader.h"

#if defined(__EMSCRIPTEN__) && defined(LT_WEB_MODULE_RESET)
#include <map>
#include <string>
#include "web_reload.h"

// Emscripten's dlclose does nothing, and dlopen gives back the same instance. The engine closes the
// server objects module after each game session and expects fresh globals in the next one, so this
// loader counts the opens. At the last close it runs the module's static destructors and resets its
// data; at the next open it runs its constructors again.
namespace
{
struct WebModule
{
	std::string name;
	int opens = 0;
	bool cleared = false;
};
std::map<void *, WebModule> g_webModules;
}
#endif

HLTMODULE LTLibraryLoader::OpenLibrary(const char* pSoName)
{
	HLTMODULE handle = ::dlopen(pSoName, RTLD_NOW);
	
	if (handle == nullptr)
	{
		 std::cout << "Failed loading module '" << pSoName << "': " << ::dlerror() << '\n';
	}
#if defined(__EMSCRIPTEN__) && defined(LT_WEB_MODULE_RESET)
	else if (handle != ::dlopen(NULL, 0))
	{
		WebModule &m = g_webModules[handle];
		m.name = pSoName;
		if (m.opens++ == 0 && m.cleared)
		{
			m.cleared = false;
			web_module_reload(handle);
		}
	}
#endif
	
	return handle;
}

void LTLibraryLoader::CloseLibrary(const HLTMODULE hModule)
{
#if defined(__EMSCRIPTEN__) && defined(LT_WEB_MODULE_RESET)
	auto it = g_webModules.find((void*)hModule);
	if (it != g_webModules.end() && it->second.opens > 0 && --it->second.opens == 0)
	{
		it->second.cleared = web_module_unload((void*)hModule, it->second.name.c_str());
	}
#endif
	::dlclose((void*)hModule);
}

bool LTLibraryLoader::IsLibraryLoaded(const char* pFileName)
{
	return !!GetLibraryHandle(pFileName);
}

HLTMODULE LTLibraryLoader::GetLibraryHandle(const char* pFileName)
{
	void* hModule = ::dlopen(pFileName, RTLD_NOLOAD);
#if defined(__EMSCRIPTEN__) && defined(LT_WEB_MODULE_RESET)
	// A module that the engine closed counts as not loaded, as after a native dlclose.
	auto it = g_webModules.find(hModule);
	if (it != g_webModules.end() && it->second.opens == 0)
		return nullptr;
#endif
	return hModule;
}

HLTMODULE LTLibraryLoader::GetMainHandle()
{
	return ::dlopen(NULL, 0);
}

HLTPROC LTLibraryLoader::GetProcAddress(HLTMODULE hModule, const char* pProcName)
{
	return ::dlsym(hModule, pProcName);
}
