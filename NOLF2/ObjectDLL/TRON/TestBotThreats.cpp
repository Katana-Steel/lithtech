#include "StdAfx.h"
#include "TestBotThreats.h"
#include "PlayerObj.h"
#include "AI.h"
#include "AIBrain.h"
#include "AIButeMgr.h"
#include "AITarget.h"
#include "AINode.h"
#include "AIGoalAbstract.h"
#include "AIGoalMgr.h"
#include "AIGoalButeMgr.h"
#include "AIState.h"
#include "AnimationMgr.h"
#include "CharacterMgr.h"
#include "CharacterAlignment.h"
#include "Projectile.h"
#include "Weapon.h"
#include "FXButeMgr.h"
#include "CoreDump.h"
#include "PatchRoutine.h"
#include "SecRezzer.h"
#include "Prop.h"
#include "Scanner.h"
#include "AISenseRecorderAbstract.h"
#include "TronPlayerObj.h"
#include "ServerUtilities.h"
#include "SurfaceFunctions.h"
#include "CharacterHitBox.h"
#include <map>
#include <stdarg.h>
#include <stdio.h>
#include <vector>

namespace
{
	// The attack ranges of an AI are in its brain, which is protected: a pointer to member reads it.
	struct BrainData : public CAIBrain
	{
		static const AIBM_Brain* Get(CAIBrain* pBrain) { return pBrain ? pBrain->*(&BrainData::m_pBrain) : LTNULL; }
	};

	// The template of an AI is protected: a pointer to member reads it.
	struct AIData : public CAI
	{
		static const AIBM_Template* Template(CAI* pAI) { return pAI->*(&AIData::m_pAITemplate); }
	};

	// The weapon of a projectile is protected: a pointer to member reads it.
	struct ProjectileData : public CProjectile
	{
		static const WEAPON* Weapon(CProjectile* p) { return p->*(&ProjectileData::m_pWeaponData); }
	};

	void AppendF(std::string& s, const char* szFormat, ...)
	{
		char szBuf[512];
		va_list args;
		va_start(args, szFormat);
		vsnprintf(szBuf, sizeof(szBuf), szFormat, args);
		va_end(args);
		s += szBuf;
	}

	std::string NameOf(HOBJECT hObj)
	{
		char szName[128];
		if (!hObj || g_pLTServer->GetObjectName(hObj, szName, sizeof(szName)) != LT_OK || !szName[0]) return "-";
		for (char* p = szName; *p; ++p) if (*p == ' ') *p = '_';
		return szName;
	}

	bool GeometryOnly(HOBJECT hObj, void* pUserData)
	{
		return hObj != (HOBJECT)pUserData && (IsMainWorld(hObj) || GetObjectType(hObj) == OT_WORLDMODEL);
	}

	bool ClearLine(const LTVector& vFrom, const LTVector& vTo, HOBJECT hIgnore)
	{
		IntersectQuery query;
		IntersectInfo info;
		query.m_From = vFrom;
		query.m_To = vTo;
		query.m_Flags = INTERSECT_OBJECTS | IGNORE_NONSOLID | INTERSECT_HPOLY;
		query.m_FilterFn = GeometryOnly;
		query.m_pUserData = hIgnore;
		return !g_pLTServer->IntersectSegment(&query, &info);
	}

	bool IsVisible(HOBJECT hObj)
	{
		uint32 dwFlags = 0;
		g_pCommonLT->GetObjectFlags(hObj, OFT_Flags, dwFlags);
		return (dwFlags & FLAG_VISIBLE) != 0;
	}

	struct Hostile
	{
		CAI*		pAI;
		LTVector	vEye;
	};

	void GetHostiles(CPlayerObj* pPlayer, float fRadius, std::vector<Hostile>& aOut)
	{
		LTVector vPlayer;
		g_pLTServer->GetObjectPos(pPlayer->m_hObject, &vPlayer);
		CTList<CCharacter*>* pList = g_pCharacterMgr->GetCharacterList(CCharacterMgr::kList_AIs);
		for (CCharacter** ppChar = pList ? pList->GetItem(TLIT_FIRST) : LTNULL; ppChar; ppChar = pList->GetItem(TLIT_NEXT))
		{
			CCharacter* pChar = *ppChar;
			if (!pChar || pChar->IsDead() || !IsAI(pChar->m_hObject)) continue;
			if (GetRelativeAlignment(pPlayer->GetRelationSet(), pChar->GetRelationData()) != BAD) continue;
			LTVector vPos;
			g_pLTServer->GetObjectPos(pChar->m_hObject, &vPos);
			if (fRadius > 0.0f && vPos.Dist(vPlayer) > fRadius) continue;
			Hostile h;
			h.pAI = (CAI*)pChar;
			h.vEye = h.pAI->GetEyePosition();
			aOut.push_back(h);
		}
	}


	struct DiscImpacts
	{
		int			nThrows, nWall, nEnemy, nCharacter, nOther, nEnemyBlocked;
		LTVector	vLastWall;
		std::string	sLastEnemy;
		std::map<HOBJECT, bool>	mapImpacted;	// the discs of the player in the air: true after their first impact
	};

	DiscImpacts& Impacts()
	{
		static DiscImpacts s_Impacts = { 0, 0, 0, 0, 0, 0, LTVector(0.0f, 0.0f, 0.0f), std::string("-"), std::map<HOBJECT, bool>() };
		return s_Impacts;
	}

	HOBJECT ModelOf(HOBJECT hObj)
	{
		if (hObj && IsCharacterHitBox(hObj))
		{
			CCharacterHitBox* pHitBox = (CCharacterHitBox*)g_pLTServer->HandleToObject(hObj);
			if (pHitBox) return pHitBox->GetModelObject();
		}
		return hObj;
	}

	// CProjectile::HandleTouch: a projectile hits the world, an object that is solid or takes rays, and not the player
	// that throws it, another projectile or an object that ignores projectiles.
	bool StopsPlayerDisc(HOBJECT hObj, void* pUserData)
	{
		static HCLASS s_hProjectile = g_pLTServer->GetClass("CProjectile");
		if (IsMainWorld(hObj)) return true;
		if (ModelOf(hObj) == (HOBJECT)pUserData) return false;
		if (s_hProjectile && g_pLTServer->IsKindOf(g_pLTServer->GetObjectClass(hObj), s_hProjectile)) return false;
		uint32 dwFlags = 0, dwUser = 0;
		g_pCommonLT->GetObjectFlags(hObj, OFT_Flags, dwFlags);
		g_pCommonLT->GetObjectFlags(hObj, OFT_User, dwUser);
		return (dwFlags & (FLAG_SOLID | FLAG_RAYHIT)) && !(dwUser & USRFLG_IGNORE_PROJECTILES);
	}

	void ForEachObject(HCLASS hClass, std::vector<HOBJECT>& aOut)
	{
		for (int nList = 0; nList < 2; ++nList)
		{
			HOBJECT hObj = LTNULL;
			while ((hObj = (nList == 0 ? g_pLTServer->GetNextObject(hObj) : g_pLTServer->GetNextInactiveObject(hObj))) != LTNULL)
			{
				if (g_pLTServer->IsKindOf(g_pLTServer->GetObjectClass(hObj), hClass)) aOut.push_back(hObj);
			}
		}
	}
}

std::string TestBotThreats::Describe(CPlayerObj* pPlayer, float fRadius)
{
	std::string s;
	if (!pPlayer) return s;
	LTVector vPlayer;
	g_pLTServer->GetObjectPos(pPlayer->m_hObject, &vPlayer);
	std::vector<Hostile> aHostiles;
	GetHostiles(pPlayer, fRadius, aHostiles);
	for (size_t i = 0; i < aHostiles.size(); ++i)
	{
		CAI* pAI = aHostiles[i].pAI;
		LTVector vPos, vVel, vDims;
		g_pLTServer->GetObjectPos(pAI->m_hObject, &vPos);
		g_pPhysicsLT->GetVelocity(pAI->m_hObject, &vVel);
		g_pPhysicsLT->GetObjectDims(pAI->m_hObject, &vDims);
		CAITarget* pTarget = pAI->GetTarget();
		bool bTargetsPlayer = pAI->HasTarget() && pTarget && pTarget->GetObject() == pPlayer->m_hObject;
		bool bCanShoot = bTargetsPlayer && pTarget->IsVisibleFromWeapon();
		const AIBM_Brain* pBrain = BrainData::Get(pAI->GetBrain());
		CWeapon* pWeapon = pAI->GetCurrentWeapon();
		const char* szWeapon = pWeapon && pWeapon->GetWeaponData() ? pWeapon->GetWeaponData()->szName : "-";
		LTVector vChest = vPos;
		vChest.y += vDims.y * 0.3f;
		const WEAPON* pData = pWeapon ? pWeapon->GetWeaponData() : LTNULL;
		const AMMO* pAmmo = pWeapon ? pWeapon->GetAmmoData() : LTNULL;
		int nRangeStatus = pAI->HasTarget() && pAI->GetBrain() && pData ? (int)pAI->GetBrain()->GetRangeStatus((EnumAIWeaponType)pData->nAIWeaponType) : -1;
		// A locked fire animation keeps the shot along the torso forward if the player is more than 30 degrees off it
		// (CAIHumanStrategyShootBurst::UpdateFiring).
		CAnimationContext* pAnim = pAI->GetAnimationContext();
		EnumAnimProp eAction = pAnim ? pAnim->GetCurrentProp(kAPG_WeaponAction) : kAP_None;
		bool bFireLocked = pAnim && pAnim->IsLocked() && (eAction == kAP_Fire || eAction == kAP_FireSecondary);
		LTVector vTorso = pAI->GetTorsoForward();
		AppendF(s, "E %s %.0f %.0f %.0f %.0f %.0f %.0f %.0f %.0f %d %d %d %.0f %.0f %.0f %.0f %s %d %d %.0f %.0f %.0f %.2f %.2f %d %d %d %s %d %.3f %.3f %d %d\n", NameOf(pAI->m_hObject).c_str(),
			vPos.x, vPos.y, vPos.z, vVel.x, vVel.y, vVel.z, vDims.y, vPos.Dist(vPlayer),
			ClearLine(aHostiles[i].vEye, vPlayer, pPlayer->m_hObject) ? 1 : 0, bTargetsPlayer ? 1 : 0, bCanShoot ? 1 : 0,
			pAI->GetDestructible()->GetHitPoints(), pAI->GetDestructible()->GetMaxHitPoints(),
			pBrain ? pBrain->fAttackRangedRangeMin : 0.0f, pBrain ? pBrain->fAttackRangedRangeMax : 0.0f, szWeapon[0] ? szWeapon : "-",
			pData ? pData->nAIWeaponType : -1, nRangeStatus, pBrain ? pBrain->fAttackThrownRangeMin : 0.0f, pBrain ? pBrain->fAttackThrownRangeMax : 0.0f,
			pBrain ? pBrain->fAttackMeleeRangeMax : 0.0f, pData ? pData->fAIMinBurstInterval : 0.0f, pData ? pData->fAIMaxBurstInterval : 0.0f,
			pAmmo ? pAmmo->nInstDamage : 0, pAmmo ? pAmmo->nAreaDamageRadius : 0,
			pAmmo && pAmmo->pProjectileFX ? pAmmo->pProjectileFX->nVelocity : 0, pAI->GetState() ? pAI->GetState()->GetName() : "-",
			bFireLocked ? 1 : 0, vTorso.x, vTorso.z, pAI->GetPrimaryWeapon() ? pAI->GetPrimaryWeapon()->GetAmmoInClip() : -1, pAI->IsDefending() ? 1 : 0);
	}

	static HCLASS s_hProjectile = g_pLTServer->GetClass("CProjectile");
	std::vector<HOBJECT> aObjects;
	if (s_hProjectile) ForEachObject(s_hProjectile, aObjects);
	for (size_t i = 0; i < aObjects.size(); ++i)
	{
		CProjectile* pProjectile = (CProjectile*)g_pLTServer->HandleToObject(aObjects[i]);
		HOBJECT hFirer = pProjectile ? pProjectile->GetFiredFrom() : LTNULL;
		if (!hFirer || hFirer == pPlayer->m_hObject) continue;
		LTVector vPos, vVel;
		g_pLTServer->GetObjectPos(aObjects[i], &vPos);
		if (vPos.Dist(vPlayer) > 1500.0f) continue;
		g_pPhysicsLT->GetVelocity(aObjects[i], &vVel);
		const WEAPON* pProjectileWeapon = ProjectileData::Weapon(pProjectile);
		AppendF(s, "P %.0f %.0f %.0f %.0f %.0f %.0f %s %s\n", vPos.x, vPos.y, vPos.z, vVel.x, vVel.y, vVel.z, NameOf(hFirer).c_str(),
			pProjectileWeapon && pProjectileWeapon->szName[0] ? pProjectileWeapon->szName : "-");
	}

	// A Finder is a hitscan sentry, not an AI: it hits each 0.75 s while it sees the player (Finder::Fire).
	static HCLASS s_hFinder = g_pLTServer->GetClass("Finder");
	aObjects.clear();
	if (s_hFinder) ForEachObject(s_hFinder, aObjects);
	for (size_t i = 0; i < aObjects.size(); ++i)
	{
		Prop* pFinder = (Prop*)g_pLTServer->HandleToObject(aObjects[i]);
		if (!pFinder || !IsVisible(aObjects[i])) continue;
		LTVector vPos;
		g_pLTServer->GetObjectPos(aObjects[i], &vPos);
		if (vPos.Dist(vPlayer) > LTMAX(fRadius, 1500.0f)) continue;
		CDestructible* pDamage = pFinder->GetDestructible();
		AppendF(s, "F %s %.0f %.0f %.0f %d %.0f %.0f\n", NameOf(aObjects[i]).c_str(), vPos.x, vPos.y, vPos.z, ClearLine(vPos, vPlayer, pPlayer->m_hObject) ? 1 : 0,
			pDamage ? pDamage->GetHitPoints() : -1.0f, pDamage ? pDamage->GetMaxHitPoints() : -1.0f);
	}

	// A security rezzer brings ICs until the player disables it: with an activation while it is idle (it needs the
	// permission sets of the rezzer), or with damage while it spawns.
	static HCLASS s_hRezzer = g_pLTServer->GetClass("SecRezzer");
	aObjects.clear();
	if (s_hRezzer) ForEachObject(s_hRezzer, aObjects);
	CTronPlayerObj* pTronPlayer = dynamic_cast<CTronPlayerObj*>(pPlayer);
	uint8 nPlayerSets = pTronPlayer ? pTronPlayer->GetPSets() : 0;
	for (size_t i = 0; i < aObjects.size(); ++i)
	{
		SecRezzer* pRezzer = (SecRezzer*)g_pLTServer->HandleToObject(aObjects[i]);
		if (!pRezzer || !IsVisible(aObjects[i])) continue;
		LTVector vPos;
		g_pLTServer->GetObjectPos(aObjects[i], &vPos);
		if (vPos.Dist(vPlayer) > LTMAX(fRadius, 1500.0f)) continue;
		uint32 dwUser = 0;
		g_pCommonLT->GetObjectFlags(aObjects[i], OFT_User, dwUser);
		bool bCanDisable = pRezzer->IsIdle() && (dwUser & USRFLG_CAN_ACTIVATE) && (nPlayerSets & pRezzer->GetPSets()) == pRezzer->GetPSets();
		AppendF(s, "Z %s %.0f %.0f %.0f %d %d %d %d %d %d\n", NameOf(aObjects[i]).c_str(), vPos.x, vPos.y, vPos.z, pRezzer->IsDisabled() ? 1 : 0,
			bCanDisable ? 1 : 0, pRezzer->IsSpawning() ? 1 : 0, (int)pRezzer->GetPSets(), (int)nPlayerSets, (dwUser & USRFLG_CAN_ACTIVATE) ? 1 : 0);
	}

	// The last damage of the player: the fight gives each loss of health to the AI that did it.
	CDestructible* pPlayerDamage = pPlayer->GetDestructible();
	if (pPlayerDamage) AppendF(s, "L %s %d %.1f\n", NameOf(pPlayerDamage->GetLastDamager()).c_str(), (int)pPlayerDamage->GetLastDamageType(), pPlayerDamage->GetLastDamage());
	const DiscImpacts& d = Impacts();
	AppendF(s, "S %d %d %d %d %d %.0f %.0f %.0f %d %s\n", d.nThrows, d.nWall, d.nEnemy, d.nCharacter, d.nOther, d.vLastWall.x, d.vLastWall.y, d.vLastWall.z, d.nEnemyBlocked, d.sLastEnemy.c_str());

	const char* const aszHealth[] = { "CoreDump", "PatchRoutine" };
	for (int n = 0; n < 2; ++n)
	{
		HCLASS hClass = g_pLTServer->GetClass(aszHealth[n]);
		aObjects.clear();
		if (hClass) ForEachObject(hClass, aObjects);
		for (size_t i = 0; i < aObjects.size(); ++i)
		{
			// A patch routine has no model: it is not visible. Its use flag goes off when it is empty.
			uint32 dwUser = 0;
			g_pCommonLT->GetObjectFlags(aObjects[i], OFT_User, dwUser);
			if (n == 0 ? !IsVisible(aObjects[i]) : !(dwUser & USRFLG_CAN_ACTIVATE)) continue;
			LTVector vPos;
			g_pLTServer->GetObjectPos(aObjects[i], &vPos);
			if (vPos.Dist(vPlayer) > LTMAX(fRadius, 1500.0f)) continue;
			float fHealth = -1.0f, fEnergy = -1.0f;
			if (n == 0)
			{
				CoreDump* pDump = (CoreDump*)g_pLTServer->HandleToObject(aObjects[i]);
				if (pDump) fHealth = pDump->GetHitPoints(), fEnergy = pDump->GetEnergy();
			}
			else
			{
				PatchRoutine* pPatch = (PatchRoutine*)g_pLTServer->HandleToObject(aObjects[i]);
				if (pPatch) fHealth = (float)pPatch->GetHealth(), fEnergy = (float)pPatch->GetEnergy();
			}
			AppendF(s, "H %s %.0f %.0f %.0f %s %.0f %.0f\n", NameOf(aObjects[i]).c_str(), vPos.x, vPos.y, vPos.z, aszHealth[n], fHealth, fEnergy);
		}
	}
	return s;
}

std::string TestBotThreats::DescribeCover(CPlayerObj* pPlayer, float fRadius, bool bFinders)
{
	std::string s;
	if (!pPlayer) return s;
	LTVector vPlayer;
	g_pLTServer->GetObjectPos(pPlayer->m_hObject, &vPlayer);
	std::vector<Hostile> aHostiles;
	GetHostiles(pPlayer, 3000.0f, aHostiles);
	HCLASS hCover = g_pLTServer->GetClass("AINodeCover");
	std::vector<HOBJECT> aNodes;
	if (hCover) ForEachObject(hCover, aNodes);
	static HCLASS s_hFinder = g_pLTServer->GetClass("Finder");
	std::vector<HOBJECT> aFinders;
	if (s_hFinder && bFinders) ForEachObject(s_hFinder, aFinders);
	for (size_t i = 0; i < aNodes.size(); ++i)
	{
		AINode* pNode = (AINode*)g_pLTServer->HandleToObject(aNodes[i]);
		if (!pNode || pNode->IsDisabled() || pNode->GetPos().Dist(vPlayer) > fRadius) continue;
		// The player hides crouched at a cover node: the head of a crouched player must stay hidden.
		LTVector vHead = pNode->GetPos();
		vHead.y += 24.0f;
		bool bSeen = false;
		for (size_t h = 0; h < aHostiles.size() && !bSeen; ++h) bSeen = ClearLine(aHostiles[h].vEye, vHead, pPlayer->m_hObject);
		for (size_t f = 0; f < aFinders.size() && !bSeen; ++f)
		{
			CScanner* pFinder = (CScanner*)g_pLTServer->HandleToObject(aFinders[f]);
			if (!pFinder || !IsVisible(aFinders[f]) || pFinder->GetDestructible()->IsDead()) continue;
			LTVector vFinder;
			g_pLTServer->GetObjectPos(aFinders[f], &vFinder);
			bSeen = vFinder.Dist(vHead) < pFinder->GetSenseDistance(kSense_SeeEnemy) && ClearLine(vFinder, vHead, aFinders[f]);
		}
		if (!bSeen) AppendF(s, "C %s %.0f %.0f %.0f\n", NameOf(aNodes[i]).c_str(), pNode->GetPos().x, pNode->GetPos().y, pNode->GetPos().z);
	}
	return s;
}

std::string TestBotThreats::DescribeAIData(CPlayerObj* pPlayer, float fRadius)
{
	std::string s;
	if (!pPlayer) return s;
	std::vector<Hostile> aHostiles;
	GetHostiles(pPlayer, fRadius, aHostiles);
	for (size_t i = 0; i < aHostiles.size(); ++i)
	{
		CAI* pAI = aHostiles[i].pAI;
		const AIBM_Brain* b = BrainData::Get(pAI->GetBrain());
		const AIBM_Template* t = AIData::Template(pAI);
		CAIGoalMgr* pGoals = pAI->GetGoalMgr();
		CWeapon* pWeapon = pAI->GetCurrentWeapon();
		const WEAPON* w = pWeapon ? pWeapon->GetWeaponData() : LTNULL;
		const AMMO* a = pWeapon ? pWeapon->GetAmmoData() : LTNULL;
		AppendF(s, "AI %s template=%s brain=%s state=%s", NameOf(pAI->m_hObject).c_str(), t ? t->szName : "-", b ? b->szName : "-",
			pAI->GetState() ? pAI->GetState()->GetName() : "-");
		if (t) AppendF(s, " accuracy=%.2f defense=%.2f hp=%.0f run=%.0f", t->fAccuracy, t->fDefensePercentage, t->fHitPoints, t->fRunSpeed);
		if (b)
		{
			AppendF(s, " ranged=%.0f-%.0f thrown=%.0f-%.0f melee=%.0f-%.0f", b->fAttackRangedRangeMin, b->fAttackRangedRangeMax,
				b->fAttackThrownRangeMin, b->fAttackThrownRangeMax, b->fAttackMeleeRangeMin, b->fAttackMeleeRangeMax);
			AppendF(s, " dodgeVector=%.2f/%.2f/%.2f shuffle=%.0f@%.2f roll=%.0f@%.2f block=%.2f", b->fDodgeVectorCheckTime, b->fDodgeVectorCheckChance,
				b->fDodgeVectorDelayTime, b->fDodgeVectorShuffleDist, b->fDodgeVectorShuffleChance, b->fDodgeVectorRollDist, b->fDodgeVectorRollChance,
				b->fDodgeVectorBlockChance);
			AppendF(s, " dodgeProjectile=%.2f/%.2f/%.2f flee=%.2f", b->fDodgeProjectileCheckTime, b->fDodgeProjectileCheckChance,
				b->fDodgeProjectileDelayTime, b->fDodgeProjectileFleeChance);
			AppendF(s, " cover=%.1f+%.1f uncover=%.1f+%.1f reaction=%.2f coverCheck=%.1f@%.2f chase=%.1f", b->fAttackFromCoverCoverTime,
				b->fAttackFromCoverCoverTimeRandom, b->fAttackFromCoverUncoverTime, b->fAttackFromCoverUncoverTimeRandom, b->fAttackFromCoverReactionTime,
				b->fAttackCoverCheckTime, b->fAttackCoverCheckChance, b->fAttackChaseTime);
		}
		if (w) AppendF(s, " aiWeaponType=%d", w->nAIWeaponType);
		if (w) AppendF(s, " weapon=%s range=%d burst=%.2f-%.2f shots=%d-%d", w->szName, w->nRange, w->fAIMinBurstInterval, w->fAIMaxBurstInterval,
			w->nAIMinBurstShots, w->nAIMaxBurstShots);
		if (a) AppendF(s, " ammo=%s damage=%d area=%d/%d speed=%d", a->szName, a->nInstDamage, a->nAreaDamage, a->nAreaDamageRadius,
			a->pProjectileFX ? a->pProjectileFX->nVelocity : 0);
		if (pGoals)
		{
			AIGBM_GoalSet* pSet = g_pAIGoalButeMgr->GetGoalSet(pGoals->GetGoalSetIndex());
			AppendF(s, " goalset=%s goals=", pSet ? pSet->szName : "-");
			for (AIGOAL_LIST::const_iterator it = pGoals->BeginGoals(); it != pGoals->EndGoals(); ++it)
			{
				AppendF(s, "%s%s:%.0f,", *it == pGoals->GetCurrentGoal() ? "*" : "", s_aszGoalTypes[(*it)->GetGoalType()], (*it)->GetCurImportance());
			}
		}
		s += "\n";
	}
	return s;
}

void TestBotThreats::NoteDiscThrow(HOBJECT hFirer, HOBJECT hDisc)
{
	if (!hFirer || !IsPlayer(hFirer)) return;
	DiscImpacts& d = Impacts();
	// The engine can give the handle of a removed disc to a new one: a throw starts its entry again.
	if (d.mapImpacted.size() > 64) d.mapImpacted.clear();
	d.mapImpacted[hDisc] = false;
	d.nThrows++;
}

void TestBotThreats::NoteDiscImpact(HOBJECT hFirer, HOBJECT hDisc, HOBJECT hObj)
{
	CollisionInfo info;
	g_pLTServer->GetLastCollision(&info);
	NoteDiscCollision(hFirer, hDisc, hObj, info.m_hPoly != INVALID_HPOLY && GetSurfaceType(info.m_hPoly) == ST_INVISIBLE, false);
}

void TestBotThreats::NoteDiscCollision(HOBJECT hFirer, HOBJECT hDisc, HOBJECT hObj, bool bInvisibleSurface, bool bBlocked)
{
	if (!hFirer || !IsPlayer(hFirer)) return;
	DiscImpacts& d = Impacts();
	std::map<HOBJECT, bool>::iterator it = d.mapImpacted.find(hDisc);
	if (it == d.mapImpacted.end() || it->second) return;
	HOBJECT hModel = ModelOf(hObj);
	if (hModel && (IsMainWorld(hModel) || GetObjectType(hModel) == OT_WORLDMODEL))
	{
		// CProjectile::HandleTouch: a projectile goes through an invisible surface and a world model that is not solid.
		if (bInvisibleSurface) return;
		uint32 dwFlags = 0;
		g_pCommonLT->GetObjectFlags(hModel, OFT_Flags, dwFlags);
		if (!IsMainWorld(hModel) && !(dwFlags & (FLAG_SOLID | FLAG_RAYHIT))) return;
	}
	it->second = true;
	if (!hModel) d.nOther++;
	else if (IsMainWorld(hModel) || GetObjectType(hModel) == OT_WORLDMODEL)
	{
		d.nWall++;
		g_pLTServer->GetObjectPos(hDisc, &d.vLastWall);
	}
	else if (IsCharacter(hModel))
	{
		CCharacter* pFirer = (CCharacter*)g_pLTServer->HandleToObject(hFirer);
		CCharacter* pHit = (CCharacter*)g_pLTServer->HandleToObject(hModel);
		if (pFirer && pHit && GetRelativeAlignment(pFirer->GetRelationSet(), pHit->GetRelationData()) == BAD)
		{
			d.nEnemy++;
			if (bBlocked) d.nEnemyBlocked++;
			d.sLastEnemy = NameOf(hModel);
		}
		else d.nCharacter++;
	}
	else d.nOther++;
}

std::string TestBotThreats::DescribeFireLine(CPlayerObj* pPlayer, const LTVector& vFrom, const LTVector& vTo)
{
	std::string s;
	LTVector vDir = vTo - vFrom;
	float fLength = vDir.Mag();
	if (fLength < 1.0f) return "clear 0";
	vDir /= fLength;
	LTVector vStart = vFrom;
	// The aim point is inside the box of the target, or near it with the lead: the line goes on a little to touch it.
	LTVector vEnd = vTo + vDir * 32.0f;
	for (int nPass = 0; nPass < 8; ++nPass)
	{
		IntersectQuery query;
		IntersectInfo info;
		query.m_From = vStart;
		query.m_To = vEnd;
		query.m_Flags = INTERSECT_OBJECTS | INTERSECT_HPOLY;
		query.m_FilterFn = StopsPlayerDisc;
		query.m_pUserData = pPlayer ? pPlayer->m_hObject : LTNULL;
		if (!g_pLTServer->IntersectSegment(&query, &info)) return "clear 0";
		float fAt = info.m_Point.Dist(vFrom);
		HOBJECT hModel = ModelOf(info.m_hObject);
		if (!hModel || IsMainWorld(hModel) || GetObjectType(hModel) == OT_WORLDMODEL)
		{
			// CProjectile::HandleTouch: a projectile goes through an invisible surface.
			if (info.m_hPoly != INVALID_HPOLY && GetSurfaceType(info.m_hPoly) == ST_INVISIBLE)
			{
				vStart = info.m_Point + vDir * 2.0f;
				continue;
			}
			AppendF(s, "wall %.0f %s", fAt, hModel && !IsMainWorld(hModel) ? NameOf(hModel).c_str() : "world");
			return s;
		}
		if (IsCharacter(hModel))
		{
			// The disc hurts each enemy on the line: only a character that is not hostile is in the way.
			CCharacter* pHit = (CCharacter*)g_pLTServer->HandleToObject(hModel);
			if (pPlayer && pHit && GetRelativeAlignment(pPlayer->GetRelationSet(), pHit->GetRelationData()) == BAD) return "clear 0";
			AppendF(s, "character %.0f %s", fAt, NameOf(hModel).c_str());
			return s;
		}
		AppendF(s, "object %.0f %s", fAt, NameOf(hModel).c_str());
		return s;
	}
	return "clear 0";
}

std::string TestBotThreats::DescribeSeen(CPlayerObj* pPlayer, const LTVector& vFeet, bool bWhy)
{
	std::string s;
	if (!pPlayer) return s;
	LTVector vDims;
	g_pPhysicsLT->GetObjectDims(pPlayer->m_hObject, &vDims);
	std::vector<Hostile> aHostiles;
	GetHostiles(pPlayer, 0.0f, aHostiles);
	for (size_t i = 0; i < aHostiles.size(); ++i)
	{
		CAI* pAI = aHostiles[i].pAI;
		CAISenseRecorderAbstract* pSenses = pAI->GetSenseRecorder();
		if (!pSenses || !pSenses->HasSense(kSense_SeeEnemy)) continue;
		LTFLOAT fDistanceSqr = pSenses->GetSenseDistanceSqr(kSense_SeeEnemy);
		// The sense recorder tests one point of a grid on the body at each update: up to the half dims to each side and up
		// and down from the centre. The bot tests the corners, the edge middles and the centre of the grid.
		LTVector vCentre(vFeet.x, vFeet.y + vDims.y, vFeet.z);
		LTVector vRight = vCentre - aHostiles[i].vEye;
		vRight = LTVector(-vRight.z, 0.0f, vRight.x);
		if (vRight.MagSqr() > 1.0f) vRight.Normalize();
		bool bSeen = false;
		for (int nX = -1; nX <= 1 && !bSeen; ++nX)
		{
			for (int nY = -1; nY <= 1 && !bSeen; ++nY)
			{
				LTVector vPoint = vCentre + vRight * (vDims.x * (float)nX) + LTVector(0.0f, vDims.y * 0.9f * (float)nY, 0.0f);
				bSeen = (pAI->CanSeeThrough()
					? pAI->IsObjectPositionVisibleFromEye(CAI::SeeThroughFilterFn, CAI::SeeThroughPolyFilterFn, pPlayer->m_hObject, vPoint, fDistanceSqr, LTTRUE, LTTRUE)
					: pAI->IsObjectPositionVisibleFromEye(CAI::DefaultFilterFn, LTNULL, pPlayer->m_hObject, vPoint, fDistanceSqr, LTTRUE, LTFALSE)) != LTFALSE;
			}
		}
		if (bSeen) AppendF(s, " %s:%.0f", NameOf(pAI->m_hObject).c_str(), aHostiles[i].vEye.Dist(vCentre));
		if (bWhy)
		{
			HOBJECT hBlock = LTNULL;
			LTVector vDir = vCentre - aHostiles[i].vEye;
			vDir.Normalize();
			pAI->IsObjectPositionVisibleFromEye(CAI::DefaultFilterFn, LTNULL, pPlayer->m_hObject, vCentre, fDistanceSqr, LTFALSE, LTFALSE, &hBlock);
			HOBJECT hSeeThroughBlock = LTNULL;
			bool bSeeThrough = pAI->IsObjectPositionVisibleFromEye(CAI::SeeThroughFilterFn, CAI::SeeThroughPolyFilterFn, pPlayer->m_hObject, vCentre, fDistanceSqr, LTFALSE, LTFALSE, &hSeeThroughBlock) != LTFALSE;
			bool bVolumes = pAI->IsObjectPositionVisibleFromEye(CAI::SeeThroughFilterFn, CAI::SeeThroughPolyFilterFn, pPlayer->m_hObject, vCentre, fDistanceSqr, LTFALSE, LTTRUE) != LTFALSE;
			AppendF(s, " [%s range %.0f of %.0f, facing %.2f, alert %d, see through %d, the centre ray stops at %s, the see-through ray %s, with the volumes %d, target %s, state %s]", NameOf(pAI->m_hObject).c_str(),
				aHostiles[i].vEye.Dist(vCentre), sqrtf(fDistanceSqr), vDir.Dot(pAI->GetEyeForward()), pAI->IsAlert() ? 1 : 0, pAI->CanSeeThrough() ? 1 : 0, hBlock ? NameOf(hBlock).c_str() : "-",
				bSeeThrough ? "clear" : (hSeeThroughBlock ? NameOf(hSeeThroughBlock).c_str() : "the world"), bVolumes ? 1 : 0,
				pAI->HasTarget() && pAI->GetTarget() ? NameOf(pAI->GetTarget()->GetObject()).c_str() : "-", pAI->GetState() ? pAI->GetState()->GetName() : "-");
		}
	}
	// A Finder turns its narrow view on a path: each Finder in range with a clear line counts. A '~' marks a Finder that does
	// not face the point now.
	const LTVector aPoints[3] = { LTVector(vFeet.x, vFeet.y + 16.0f, vFeet.z), LTVector(vFeet.x, vFeet.y + vDims.y, vFeet.z),
		LTVector(vFeet.x, vFeet.y + vDims.y * 1.8f, vFeet.z) };
	static HCLASS s_hFinder = g_pLTServer->GetClass("Finder");
	std::vector<HOBJECT> aObjects;
	if (s_hFinder) ForEachObject(s_hFinder, aObjects);
	for (size_t i = 0; i < aObjects.size(); ++i)
	{
		CScanner* pFinder = (CScanner*)g_pLTServer->HandleToObject(aObjects[i]);
		if (!pFinder || !IsVisible(aObjects[i]) || pFinder->GetDestructible()->IsDead()) continue;
		LTVector vPos;
		g_pLTServer->GetObjectPos(aObjects[i], &vPos);
		float fRange = pFinder->GetSenseDistance(kSense_SeeEnemy);
		for (int n = 0; n < 3; ++n)
		{
			if (vPos.Dist(aPoints[n]) >= fRange || !ClearLine(vPos, aPoints[n], aObjects[i])) continue;
			bool bInView = pFinder->CanSeePos(CAI::DefaultFilterFn, aPoints[n]) != LTFALSE;
			AppendF(s, " %s%s:%.0f", bInView ? "" : "~", NameOf(aObjects[i]).c_str(), vPos.Dist(aPoints[n]));
			break;
		}
	}
	return s.empty() ? std::string(" -") : s;
}
