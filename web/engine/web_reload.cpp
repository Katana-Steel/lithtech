// Static destructors per module, and the side module reset (see web_reload.js).
//
// With EXIT_RUNTIME=0, Emscripten links stubs that drop every __cxa_atexit call. These definitions
// replace them: they keep the destructors that side modules register, so that closing a module can
// run them, as a native dlclose does (__cxa_finalize with the module's __dso_handle). The engine's own
// destructors still never run: the browser build has no exit.
#include "web_reload.h"

#include <cstdio>
#include <cstdlib>

extern "C" void *__dso_handle;
extern "C" int web_side_module_clear(void *handle);
extern "C" int web_side_module_init(void *handle);
extern "C" int web_side_module_range(void *handle, char **pBase, unsigned *pSize);

namespace {

struct AtExit {
	void (*fn)(void *);
	void *arg;
	void *dso;
};

// Plain data, so that it works before any constructor runs.
AtExit *g_entries;
size_t g_count;
size_t g_capacity;

}

extern "C" int atexit(void (*)(void))
{
	return 0;
}

extern "C" int __cxa_atexit(void (*fn)(void *), void *arg, void *dso)
{
	if (!dso || dso == &__dso_handle)
		return 0;
	if (g_count == g_capacity) {
		size_t capacity = g_capacity ? g_capacity * 2 : 256;
		AtExit *entries = static_cast<AtExit *>(realloc(g_entries, capacity * sizeof(AtExit)));
		if (!entries)
			return -1;
		g_entries = entries;
		g_capacity = capacity;
	}
	g_entries[g_count++] = {fn, arg, dso};
	return 0;
}

extern "C" void __cxa_finalize(void *dso)
{
	if (!dso)
		return;
	// A destructor can register more entries, so walk down from the end each time.
	for (size_t i = g_count; i-- > 0;) {
		if (i >= g_count || g_entries[i].dso != dso)
			continue;
		AtExit e = g_entries[i];
		for (size_t j = i + 1; j < g_count; ++j)
			g_entries[j - 1] = g_entries[j];
		--g_count;
		e.fn(e.arg);
	}
}

bool web_module_unload(void *handle, const char *name)
{
	char *base = nullptr;
	unsigned size = 0;
	if (!web_side_module_range(handle, &base, &size)) {
		printf("web reload: %s is not a side module, it keeps its state\n", name);
		return false;
	}
	// The module's __dso_handle is one of its globals, so its entries carry an address in its memory.
	size_t before = g_count;
	for (size_t i = g_count; i-- > 0;) {
		if (i < g_count) {
			char *dso = static_cast<char *>(g_entries[i].dso);
			if (dso >= base && dso < base + size)
				__cxa_finalize(dso);
		}
	}
	printf("web reload: %s: %zu static destructors run\n", name, before - g_count);
	return web_side_module_clear(handle) != 0;
}

void web_module_reload(void *handle)
{
	web_side_module_init(handle);
}
