#ifndef __TRON_SAVE_VERSIONS_H__
#define __TRON_SAVE_VERSIONS_H__

#include "ltbasetypes.h"

// The save versions 1 to 71 are frozen in TronVersionMgr.cpp.
// Each line of TronSaveVersionList.h gets the next number, from its position.
enum ETronSaveVersion : uint32
{
	kTronSaveVersion_LastFrozen = 71,
#define TRON_SAVE_VERSION(Name) kTronSaveVersion_##Name,
#include "TronSaveVersionList.h"
#undef TRON_SAVE_VERSION
	kTronSaveVersion_End
};

constexpr uint32 kTronSaveVersion_FirstListed = kTronSaveVersion_LastFrozen + 1;
constexpr uint32 kTronSaveVersion_Current = kTronSaveVersion_End - 1;

#endif // __TRON_SAVE_VERSIONS_H__
