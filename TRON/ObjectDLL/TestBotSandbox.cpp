#include "StdAfx.h"
#include "TestBotSandbox.h"
#include "PlayerObj.h"
#include "CommandMgr.h"
#include "GameServerShell.h"
#include "ObjectTemplateMgr.h"
#include "ServerUtilities.h"
#include "SubroutineButes.h"
#include "WeaponMgr.h"
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sstream>
#include <vector>

namespace
{
	std::string Format(const char* szFormat, ...)
	{
		char szBuf[1024];
		va_list args;
		va_start(args, szFormat);
		vsnprintf(szBuf, sizeof(szBuf), szFormat, args);
		va_end(args);
		return szBuf;
	}

	std::vector<std::string> Split(const char* szArgs)
	{
		std::vector<std::string> a;
		std::istringstream in(szArgs ? szArgs : "");
		std::string s;
		while (in >> s) a.push_back(s);
		return a;
	}

	bool IsNumber(const std::string& s)
	{
		char* pEnd = LTNULL;
		strtod(s.c_str(), &pEnd);
		return !s.empty() && pEnd && *pEnd == 0;
	}

	std::string ObjectName(HOBJECT hObj)
	{
		char szName[128] = "";
		if (hObj) g_pLTServer->GetObjectName(hObj, szName, sizeof(szName));
		return szName;
	}

	bool PlayerCommand(const std::string& sMsg, std::string& sOut)
	{
		std::string sCmd = "msg player (" + sMsg + ")";
		if (!g_pCmdMgr->IsValidCmd(sCmd.c_str()))
		{
			sOut = "not a valid level command: " + sCmd;
			return false;
		}
		g_pCmdMgr->Process(sCmd.c_str(), (HOBJECT)LTNULL, (HOBJECT)LTNULL);
		sOut = sCmd;
		return true;
	}

	// spawn <template or class> [at <x> <y> <z>] [yaw <degrees>] [name <name>] [<prop> <value>; <prop> <value>...]
	// Without "at", the object comes 200 units in front of the player. A template is an object of the world with
	// Template set (as the Spawner objects use them); the properties change its copy.
	bool Spawn(const char* szArgs, CPlayerObj* pPlayer, std::string& sOut, HOBJECT& hObj)
	{
		std::vector<std::string> a = Split(szArgs);
		if (a.empty())
		{
			sOut = "spawn needs <template or class> [at <x> <y> <z>] [yaw <degrees>] [name <name>] [props]";
			return false;
		}
		LTVector vPos(0.0f, 0.0f, 0.0f);
		bool bAt = false;
		float fYaw = 0.0f;
		std::string sName;
		size_t i = 1;
		for (; i < a.size(); ++i)
		{
			if (a[i] == "at" && i + 3 < a.size() && IsNumber(a[i + 1]) && IsNumber(a[i + 2]) && IsNumber(a[i + 3]))
			{
				vPos = LTVector((float)atof(a[i + 1].c_str()), (float)atof(a[i + 2].c_str()), (float)atof(a[i + 3].c_str()));
				bAt = true;
				i += 3;
			}
			else if (a[i] == "yaw" && i + 1 < a.size() && IsNumber(a[i + 1])) fYaw = (float)atof(a[++i].c_str());
			else if (a[i] == "name" && i + 1 < a.size()) sName = a[++i];
			else break;
		}
		std::string sProps;
		for (; i < a.size(); ++i) sProps += (sProps.empty() ? "" : " ") + a[i];

		if (!bAt)
		{
			if (!pPlayer)
			{
				sOut = "spawn without \"at\" needs a player";
				return false;
			}
			LTVector vPlayer;
			LTRotation rPlayer;
			g_pLTServer->GetObjectPos(pPlayer->m_hObject, &vPlayer);
			g_pLTServer->GetObjectRotation(pPlayer->m_hObject, &rPlayer);
			LTVector vForward = rPlayer.Forward();
			vForward.y = 0.0f;
			if (vForward.MagSqr() < 0.01f) vForward = LTVector(0.0f, 0.0f, 1.0f);
			vPos = vPlayer + vForward.GetNormalized() * 200.0f;
		}
		static int s_nSpawn = 0;
		if (sName.empty()) sName = Format("Sandbox%d", s_nSpawn++);
		HOBJECT hExisting = LTNULL;
		if (FindNamedObject(sName.c_str(), hExisting, LTTRUE) == LT_OK && hExisting)
		{
			sOut = "an object named " + sName + " exists already";
			return false;
		}
		LTRotation rRot(0.0f, fYaw * MATH_PI / 180.0f, 0.0f);

		const std::string& sWhat = a[0];
		const ObjectCreateStruct* pTemplate = g_pGameServerShell->GetObjectTemplates()->FindTemplate(sWhat.c_str());
		ObjectCreateStruct theStruct;
		HCLASS hClass = LTNULL;
		if (pTemplate)
		{
			theStruct = *pTemplate;
			hClass = theStruct.m_hClass;
		}
		else
		{
			INIT_OBJECTCREATESTRUCT(theStruct);
			hClass = g_pLTServer->GetClass(sWhat.c_str());
		}
		if (!hClass)
		{
			sOut = "no template and no class named " + sWhat;
			return false;
		}
		theStruct.m_Pos = vPos;
		theStruct.m_Rotation = rRot;
		SAFE_STRCPY(theStruct.m_Name, sName.c_str());
		theStruct.m_cProperties.AddProp("Name", GenericProp(sName.c_str(), LT_PT_STRING));
		theStruct.m_cProperties.AddProp("Pos", GenericProp(vPos, LT_PT_VECTOR));
		theStruct.m_cProperties.AddProp("Rotation", GenericProp(rRot, LT_PT_ROTATION));
		theStruct.m_cProperties.AddProp("Template", GenericProp(false, LT_PT_BOOL));
		BaseClass* pObj = (BaseClass*)g_pLTServer->CreateObjectProps(hClass, &theStruct, sProps.c_str());
		if (!pObj || !pObj->m_hObject)
		{
			sOut = "the engine did not create the " + sWhat;
			return false;
		}
		hObj = pObj->m_hObject;
		LTVector vNow;
		g_pLTServer->GetObjectPos(hObj, &vNow);
		sOut = Format("spawned %s (%s %s) at %.0f %.0f %.0f", ObjectName(hObj).c_str(), pTemplate ? "template" : "class", sWhat.c_str(), vNow.x, vNow.y, vNow.z);
		return true;
	}

	// give [weapon|sub|proc|prim|add] <name> [version] [condition] | give pset <1-8> | give buildpoints <n> | give ideal [part]
	// Each one sends the player the level message that the retail levels use.
	bool Give(const char* szArgs, std::string& sOut)
	{
		std::vector<std::string> a = Split(szArgs);
		if (a.empty())
		{
			sOut = "give needs [weapon|sub|proc|prim|add|pset|buildpoints|ideal] <name>";
			return false;
		}
		std::string sKind = a[0];
		std::vector<std::string> aRest(a.begin() + 1, a.end());
		static const char* const s_aKinds[] = { "weapon", "sub", "proc", "prim", "add", "pset", "buildpoints", "ideal" };
		bool bKind = false;
		for (const char* szKind : s_aKinds) bKind = bKind || sKind == szKind;
		if (!bKind)
		{
			aRest = a;
			if (g_pWeaponMgr->GetWeapon(a[0].c_str())) sKind = "weapon";
			else if (IsSubroutineName(a[0].c_str())) sKind = "sub";
			else
			{
				sOut = "no weapon and no subroutine named " + a[0] + ": give proc, prim or add for the other items";
				return false;
			}
		}
		std::string sArgs;
		for (const std::string& s : aRest) sArgs += " " + s;
		if (sKind == "ideal") return PlayerCommand("IDEALLOADOUT" + sArgs, sOut);
		if (aRest.empty())
		{
			sOut = "give " + sKind + " needs a name or a number";
			return false;
		}
		if (sKind == "weapon")
		{
			if (!g_pWeaponMgr->GetWeapon(aRest[0].c_str()))
			{
				sOut = "no weapon named " + aRest[0];
				return false;
			}
			return PlayerCommand("ACQUIREWEAPON " + aRest[0], sOut);
		}
		if (sKind == "sub")
		{
			if (!IsSubroutineName(aRest[0].c_str()))
			{
				sOut = "no subroutine named " + aRest[0];
				return false;
			}
			return PlayerCommand("ACQUIRESUB" + sArgs, sOut);
		}
		if (sKind == "pset") return PlayerCommand("ACQUIREPSET " + aRest[0], sOut);
		if (sKind == "buildpoints") return PlayerCommand("ADDBUILDPOINTS " + aRest[0], sOut);
		const char* szMsg = sKind == "proc" ? "ACQUIREPROC" : sKind == "prim" ? "ACQUIREPRIM" : "ACQUIREADD";
		bool bOk = PlayerCommand(std::string(szMsg) + " " + aRest[0], sOut);
		if (bOk) sOut += " (the server does not check this name)";
		return bOk;
	}

	// health <n> or energy <n>: sets the value (at most the maximum). Without a number, it reports it.
	bool SetPoints(bool bHealth, const char* szArgs, CPlayerObj* pPlayer, std::string& sOut)
	{
		CDestructible* pDamage = pPlayer->GetDestructible();
		std::vector<std::string> a = Split(szArgs);
		const char* szWhat = bHealth ? "health" : "energy";
		float fMax = bHealth ? pDamage->GetMaxHitPoints() : pDamage->GetMaxEnergy();
		if (!a.empty())
		{
			if (!IsNumber(a[0]) || atof(a[0].c_str()) < (bHealth ? 1.0 : 0.0))
			{
				sOut = Format("%s needs a number (health 1 or more, energy 0 or more)", szWhat);
				return false;
			}
			float fValue = LTMIN((float)atof(a[0].c_str()), fMax);
			if (bHealth) pDamage->SetHitPoints(fValue);
			else pDamage->SetEnergy(fValue);
		}
		sOut = Format("%s %.0f of %.0f", szWhat, bHealth ? pDamage->GetHitPoints() : pDamage->GetEnergy(), fMax);
		return true;
	}

	bool God(const char* szArgs, CPlayerObj* pPlayer, std::string& sOut)
	{
		std::vector<std::string> a = Split(szArgs);
		CDestructible* pDamage = pPlayer->GetDestructible();
		if (!a.empty())
		{
			if (a[0] != "on" && a[0] != "off")
			{
				sOut = "god needs on or off";
				return false;
			}
			bool bGod = a[0] == "on";
			if (bGod == !!pDamage->GetCanDamage()) pPlayer->ToggleGodMode();
			// After a load, SetClientLoaded turns damage on but keeps the saved god flag. Then one toggle only syncs them.
			if (bGod == !!pDamage->GetCanDamage())
			{
				g_pLTServer->CPrint("LTSANDBOX god: god flag and damage flag were out of sync, toggled again");
				pPlayer->ToggleGodMode();
			}
		}
		sOut = pDamage->GetCanDamage() ? "god off" : "god on";
		return true;
	}

	// push <x> <y> <z> [radius <r>] [delay <s>] [for <s>] [strength <n>]: the push of the game (CPlayerObj::PushCharacter, as an AI
	// in melee or a door does) from that point. The client pushes the player away while the player is within the radius.
	bool Push(const char* szArgs, CPlayerObj* pPlayer, std::string& sOut)
	{
		std::vector<std::string> a = Split(szArgs);
		if (a.size() < 3 || !IsNumber(a[0]) || !IsNumber(a[1]) || !IsNumber(a[2]))
		{
			sOut = "push needs <x> <y> <z> [radius <r>] [delay <s>] [for <s>] [strength <n>]";
			return false;
		}
		LTVector vPos((float)atof(a[0].c_str()), (float)atof(a[1].c_str()), (float)atof(a[2].c_str()));
		float fRadius = 200.0f, fDelay = 0.0f, fDuration = 1.0f, fStrength = 800.0f;
		for (size_t i = 3; i + 1 < a.size(); i += 2)
		{
			float f = (float)atof(a[i + 1].c_str());
			if (a[i] == "radius") fRadius = f;
			else if (a[i] == "delay") fDelay = f;
			else if (a[i] == "for") fDuration = f;
			else if (a[i] == "strength") fStrength = f;
			else
			{
				sOut = "push: unknown option " + a[i];
				return false;
			}
		}
		pPlayer->PushCharacter(vPos, fRadius, fDelay, fDuration, fStrength);
		sOut = Format("push from (%.0f %.0f %.0f), radius %.0f, after %.1f s, for %.1f s, strength %.0f", vPos.x, vPos.y, vPos.z, fRadius, fDelay, fDuration, fStrength);
		return true;
	}

	bool Remove(const char* szArgs, std::string& sOut)
	{
		std::vector<std::string> a = Split(szArgs);
		if (a.empty())
		{
			sOut = "remove needs an object name";
			return false;
		}
		HOBJECT hObj = LTNULL;
		if (FindNamedObject(a[0].c_str(), hObj, LTTRUE) != LT_OK || !hObj)
		{
			sOut = "no object named " + a[0];
			return false;
		}
		if (IsPlayer(hObj))
		{
			sOut = "remove cannot remove the player";
			return false;
		}
		g_pLTServer->RemoveObject(hObj);
		sOut = "removed " + a[0];
		return true;
	}
}

bool TestBotSandbox::Handle(const std::string& sVerb, const char* szArgs, CPlayerObj* pPlayer, bool& bOk, std::string& sOut, HOBJECT& hObj)
{
	if (sVerb != "spawn" && sVerb != "give" && sVerb != "god" && sVerb != "health" && sVerb != "energy" && sVerb != "remove" && sVerb != "push") return false;
	g_pLTServer->CPrint("LTSANDBOX %s %s", sVerb.c_str(), szArgs);
	hObj = LTNULL;
	if (!pPlayer && sVerb != "spawn" && sVerb != "remove")
	{
		bOk = false;
		sOut = "no player";
	}
	else if (sVerb == "spawn") bOk = Spawn(szArgs, pPlayer, sOut, hObj);
	else if (sVerb == "give") bOk = Give(szArgs, sOut);
	else if (sVerb == "god") bOk = God(szArgs, pPlayer, sOut);
	else if (sVerb == "health" || sVerb == "energy") bOk = SetPoints(sVerb == "health", szArgs, pPlayer, sOut);
	else if (sVerb == "push") bOk = Push(szArgs, pPlayer, sOut);
	else bOk = Remove(szArgs, sOut);
	g_pLTServer->CPrint("LTSANDBOX %s %s: %s", sVerb.c_str(), bOk ? "ok" : "fail", sOut.c_str());
	return true;
}
