#include "StdAfx.h"
#include "LightCycleLooseWalls.h"
#include "LightCycleButeMgr.h"

void CLightCycleLooseWalls::Clear()
{
	for (uint32 i = 0; i < m_Walls.size(); i++)
	{
		debug_delete(m_Walls[i]);
	}
	m_Walls.clear();
}

void CLightCycleLooseWalls::AddSevered(uint8 nColorId, const std::vector<LTVector>& points, float fNow, int32 nOwnerId, uint32 nPiece)
{
	if (points.size() < 2) return;

	Wall* pWall = debug_new(Wall);
	pWall->nColorId = nColorId;
	pWall->nOwnerId = nOwnerId;
	pWall->nPiece = nPiece;
	pWall->bGrowing = false;
	pWall->vGrowTo = points.back();
	pWall->Trail.Start(points[0]);
	for (uint32 i = 1; i < points.size(); i++)
	{
		pWall->Trail.AddCorner(points[i]);
	}
	const LIGHTCYCLE_GLOBALS& globals = CLightCycleButeMgr::Instance()->GetGlobals();
	pWall->Trail.StartDerez(fNow, globals.fTrailDerezDelay, globals.fTrailDerezTime);
	m_Walls.push_back(pWall);
}

void CLightCycleLooseWalls::AddSpike(uint8 nColorId, const LTVector& vFrom, const LTVector& vTo, int32 nOwnerId, uint32 nPiece)
{
	Wall* pWall = debug_new(Wall);
	pWall->nColorId = nColorId;
	pWall->nOwnerId = nOwnerId;
	pWall->nPiece = nPiece;
	pWall->bGrowing = true;
	pWall->vGrowTo = vTo;
	pWall->Trail.Start(vFrom);
	m_Walls.push_back(pWall);
}

void CLightCycleLooseWalls::StopSpikes(uint8 nColorId, float fNow)
{
	const LIGHTCYCLE_GLOBALS& globals = CLightCycleButeMgr::Instance()->GetGlobals();
	for (uint32 i = 0; i < m_Walls.size(); i++)
	{
		Wall* pWall = m_Walls[i];
		if (pWall->nColorId != nColorId || !pWall->bGrowing) continue;
		pWall->bGrowing = false;
		pWall->Trail.StartDerez(fNow, globals.fTrailSpikeDelay, globals.fTrailDerezTime);
	}
}

void CLightCycleLooseWalls::Disown(int32 nOwnerId)
{
	for (uint32 i = 0; i < m_Walls.size(); i++)
	{
		if (m_Walls[i]->nOwnerId == nOwnerId) m_Walls[i]->nOwnerId = -1;
	}
}

void CLightCycleLooseWalls::Update(float fNow, float fFrameTime)
{
	const LIGHTCYCLE_GLOBALS& globals = CLightCycleButeMgr::Instance()->GetGlobals();
	for (uint32 i = 0; i < m_Walls.size(); )
	{
		Wall* pWall = m_Walls[i];
		if (pWall->bGrowing)
		{
			LTVector vHead = pWall->Trail.GetHead();
			LTVector vLeft = pWall->vGrowTo - vHead;
			float fLeft = vLeft.Mag();
			float fStep = globals.fTrailSpikeSpeed * fFrameTime;
			if (fStep >= fLeft || globals.fTrailSpikeSpeed <= 0.0f)
			{
				pWall->Trail.SetHead(pWall->vGrowTo);
				pWall->bGrowing = false;
				pWall->Trail.StartDerez(fNow, globals.fTrailSpikeDelay, globals.fTrailDerezTime);
			}
			else
			{
				pWall->Trail.SetHead(vHead + vLeft * (fStep / fLeft));
			}
		}

		if (pWall->Trail.IsGone(fNow))
		{
			debug_delete(pWall);
			m_Walls.erase(m_Walls.begin() + i);
			continue;
		}
		i++;
	}
}

bool CLightCycleLooseWalls::Sweep(const LTVector& vFrom, const LTVector& vTo, LTVector* pvHit) const
{
	bool bHit = false;
	float fBest = 0.0f;
	for (uint32 i = 0; i < m_Walls.size(); i++)
	{
		LTVector vHit;
		if (m_Walls[i]->Trail.Sweep(vFrom, vTo, false, &vHit))
		{
			float fDist = vFrom.DistSqr(vHit);
			if (!bHit || fDist < fBest)
			{
				bHit = true;
				fBest = fDist;
				if (pvHit) *pvHit = vHit;
			}
		}
	}
	return bHit;
}

int CLightCycleLooseWalls::SideGap(const LTVector& vFrom, const LTVector& vTo, int nHalfWidth, int nBest) const
{
	for (uint32 i = 0; i < m_Walls.size(); i++)
	{
		nBest = m_Walls[i]->Trail.SideGap(vFrom, vTo, nHalfWidth, false, nBest);
	}
	return nBest;
}
