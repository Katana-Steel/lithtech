// An item that a Tron level object gives to the player: a subroutine, a procedural, a primitive,
// a permission set, an email, a help file or a custom command. Archive bins and dead characters (by their core
// dump) hold these items. The world properties are Type<n>, SubroutineName<n> and the like.

#ifndef _TRONITEM_H_
#define _TRONITEM_H_

#include <string>
#include <vector>
#include "GameBase.h"

struct TronItem
{
	TronItem() : nPSet(0) {}

	bool IsEmpty() const { return sType.empty(); }

	std::string	sType;
	std::string	sName;
	std::string	sBuild;
	std::string	sCondition;
	std::string	sCustomCmd;
	int			nPSet;
};

typedef std::vector<TronItem> TronItemArray;

// A retail character holds up to three items (Type1 to Type3).
const int kMaxCharacterTronItems = 3;

// Reads the world properties of item <nItem> (1-based) of the object that the engine now reads.
// Retail characters do not read the custom command properties, so bReadCustom is false for them.
TronItem ReadTronItemProps(int nItem, bool bReadCustom);

// Sends the ACQUIRE message of the item to the player. Returns false, with a log line,
// for an item type that the port does not support.
bool GiveTronItem(GameBase* pSender, const TronItem& item, HOBJECT hPlayer);

// The index of a build (Alpha, Beta, Gold) and of a condition (Normal, Infected, Foreign) in the
// item window message. An unknown name gives 0.
uint8 TronItemBuildIndex(const std::string& sBuild);
uint8 TronItemConditionIndex(const std::string& sCondition);

class CTronPlayerObj;

// The rolls of the Virus_scan subroutine of the player when an item window opens.
// Retail rolls only if the Virus_scan is corrupt.
struct VirusScanView
{
	VirusScanView() : bHideInfection(false), bShowFalseCondition(false) {}

	bool	bHideInfection;
	bool	bShowFalseCondition;
};

// Retail 0x1000ddfa: at the first update of a bin, each Normal or Infected item can get the
// opposite condition. A failed virus scan can show this false condition.
uint8 RollTronItemFalseCondition(uint8 nCondition);

// Retail 0x1000f6a0: two FailureChance rolls of a corrupt Virus_scan.
VirusScanView RollVirusScanView(const CTronPlayerObj* pPlayer, const char* pszWindowName);

// The condition index that the item window shows for an item.
uint8 GetShownTronItemCondition(const VirusScanView& view, const std::string& sType, const std::string& sCondition, uint8 nFalseCondition);

// Retail 0x1000fb62: a corrupt Virus_scan can infect a subroutine that the player downloads.
// If the roll infects it, sCondition changes to Infected.
void RollVirusScanInfection(const CTronPlayerObj* pPlayer, const std::string& sType, const std::string& sName,
	std::string& sCondition, const char* pszWindowName);

void SaveTronItems(ILTMessage_Write* pMsg, const TronItemArray& aItems);
void LoadTronItems(ILTMessage_Read* pMsg, TronItemArray& aItems);

#endif // _TRONITEM_H_
