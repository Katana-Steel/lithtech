#pragma once

// Runs the static destructors of a side module and gives it back the data of a fresh load.
// Returns false if the module keeps its state (logged).
bool web_module_unload(void *handle, const char *name);

// Runs the data relocations and the static constructors of a module after web_module_unload.
void web_module_reload(void *handle);
