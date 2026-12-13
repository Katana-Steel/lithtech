// ----------------------------------------------------------------------- //
//
// MODULE  : ConsoleVarRamp.h
//
// PURPOSE : The RAMPCONSOLEVAR and SINCONSOLEVAR player commands of retail
//           Tron. They change a console variable of the player client over time.
//
// ----------------------------------------------------------------------- //

#ifndef __CONSOLE_VAR_RAMP_H__
#define __CONSOLE_VAR_RAMP_H__

class CParsedMsg;

// Returns false if the command is not RAMPCONSOLEVAR or SINCONSOLEVAR.
bool HandleConsoleVarRampCommand(HCLIENT hClient, const CParsedMsg &cMsg);

#endif
