//------------------------------------------------------------------
//
//	FILE	  : Console.cpp
//
//	PURPOSE	  : Implements the console.
//
//	CREATED	  : May 7 1997
//
//	COPYRIGHT : Microsoft 1997 All Rights Reserved
//
// ------------------------------------------------------------------ //

#include "bdefs.h"
#include <cstdio>
#include <cstdlib>

#include "sysconsole_impl.h"
#include "ltpvalue.h"


// ------------------------------------------------------------------ //
// Console interface functions.
// ------------------------------------------------------------------ //

void con_Term(bool bDeleteTextLines)
{
	GETCONSOLE()->Term( bDeleteTextLines );
}

bool con_InitBare()
{
	return GETCONSOLE()->InitBare();
}

LTRESULT con_LoadBackground()
{
	return GETCONSOLE()->LoadBackground();
}

bool con_Init(LTRect *pRect, CommandHandler handler, RenderStruct *pStruct)
{
	return GETCONSOLE()->Init( pRect, handler, pStruct );
}

void con_SetErrorLog(ErrorLogFn fn)
{
	GETCONSOLE()->SetErrorLogFn( fn );
}

void con_CycleCommandsBack()
{
	GETCONSOLE()->CycleCommands( -1 );
}

void con_CycleCommandsForward()
{
	GETCONSOLE()->CycleCommands( 1 );
}

void con_Draw()
{
	if (dsi_IsConsoleEnabled ())
		GETCONSOLE()->Draw();
}

void con_DrawSmall(int nLines)
{
	if (dsi_IsConsoleEnabled ())
		GETCONSOLE()->DrawSmall( nLines );
}

static bool ConsoleToStderr()
{
	static const bool s_bConsoleStderr = getenv("LT_CONSOLE_STDERR") != nullptr;
	return s_bConsoleStderr;
}

void con_PrintString(CONCOLOR theColor, int filterLevel, const char *pMsg)
{
	if (ConsoleToStderr())
		fprintf(stderr, "CONSOLE %s\n", pMsg);
	GETCONSOLE()->PrintString( theColor, filterLevel, pMsg );
}

void con_Printf(CONCOLOR theColor, int filterLevel, const char *pMsg, ...)
{
	va_list	marker;
	if (ConsoleToStderr())
	{
		va_list copy;
		va_start(copy, pMsg);
		fputs("CONSOLE ", stderr);
		vfprintf(stderr, pMsg, copy);
		fputc('\n', stderr);
		va_end(copy);
	}
	va_start( marker, pMsg );
	GETCONSOLE()->vPrintf( theColor, filterLevel, pMsg, marker );
	va_end( marker );
}

void con_WhitePrintf(const char *pMsg, ...)
{
	va_list		marker;
	va_start( marker, pMsg );
	GETCONSOLE()->vPrintf( CONRGB(255,255,255), 0, pMsg, marker );
	va_end( marker );
}

void con_OnKeyPress(uint32 key)
{
	if (dsi_IsConsoleEnabled ())
		GETCONSOLE()->OnKeyPress( key );
}
