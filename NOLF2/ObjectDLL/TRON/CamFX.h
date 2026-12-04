// ----------------------------------------------------------------------- //
//
// MODULE  : CamFX.h
//
// PURPOSE : The CAMFX player command of retail Tron: the security camera
//           overlay of the player client.
//
// ----------------------------------------------------------------------- //

#ifndef __CAM_FX_H__
#define __CAM_FX_H__

class CParsedMsg;

// Returns false if the command is not CAMFX.
bool HandleCamFXCommand(HCLIENT hClient, const CParsedMsg &cMsg);

#endif
