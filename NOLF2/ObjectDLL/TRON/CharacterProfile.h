// ----------------------------------------------------------------------- //
//
// MODULE  : CharacterProfile.h
//
// PURPOSE : Server answer to the Profiler subroutine of the client
//
// ----------------------------------------------------------------------- //

#ifndef __CHARACTER_PROFILE_H__
#define __CHARACTER_PROFILE_H__

class CCharacter;

// Retail OBJECT.LTO 0x101297e0: a character answers the target property
// TARGET_PROP_PROFILE of the client with its name, health, armor, weapon and items.
// Returns true if the message asked for the profile.
bool HandleProfileQuery( CCharacter *pCharacter, HOBJECT hSender, ILTMessage_Read *pMsg );

#endif // __CHARACTER_PROFILE_H__
