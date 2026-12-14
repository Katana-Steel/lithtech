// SpectatorObject: a camera point for the spectators of a multiplayer light cycle world
// (retail OBJECT.LTO class SpectatorObject).

#ifndef __SPECTATOROBJECT_H__
#define __SPECTATOROBJECT_H__

#include "GameBase.h"
#include <vector>

class SpectatorObject : public GameBase
{
	public :

		SpectatorObject();
		~SpectatorObject();

		bool			IsPrimary() const { return m_bPrimary; }
		const LTVector&	GetRotationEuler() const { return m_vRotationEuler; }

		// The last Primary point of the world, else the last point, else NULL.
		static SpectatorObject* GetDefault();

	protected :

		uint32	EngineMessageFn(uint32 messageID, void *pData, LTFLOAT fData) override;

	private :

		void	ReadProp();
		void	SendClientInfo();

		LTVector	m_vRotationEuler;
		bool		m_bPrimary;

		static std::vector<SpectatorObject*> s_aSpectatorObjects;
};

#endif // __SPECTATOROBJECT_H__
