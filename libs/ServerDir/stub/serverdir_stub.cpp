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
        fprintf(stderr, "ServerDir stub: no server directory in this build, Factory_Create_IServerDirectory_Titan returns NULL\n");
    }
    return NULL;
}
