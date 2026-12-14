#include <cstdio>
#include <windows.h>
#include "ltbasedefs.h"
#include "IServerDir.h"

IServerDirectory *Factory_Create_IServerDirectory_Titan(bool, ILTCSBase &, HMODULE)
{
    static bool s_bLogged = false;
    if (!s_bLogged)
    {
        s_bLogged = true;
        fprintf(stderr, "web stub: Factory_Create_IServerDirectory_Titan returns NULL (no server directory in the browser build)\n");
    }
    return NULL;
}
