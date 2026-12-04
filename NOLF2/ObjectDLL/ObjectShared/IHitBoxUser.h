//----------------------------------------------------------------------------
//              
//	MODULE:		IHitBoxUser.h
//              
//	PURPOSE:	IHitBoxUser declaration
//              
//	CREATED:	11.04.2002
//
//	(c) 2002 Monolith Productions, Inc.  All Rights Reserved
//
//
//	COMMENTS:	-
//              
//              
//----------------------------------------------------------------------------

#ifndef __IHITBOXUSER_H__
#define __IHITBOXUSER_H__

#include "GameBase.h"
#ifdef _TRONBUILD
#include <vector>
#endif

class CAttachments;
class CAnimator;
enum ModelNode;
enum ModelSkeleton;

//----------------------------------------------------------------------------
//              
//	STRUCT:	IHitBoxUser
//              
//	PURPOSE:	
//              
//----------------------------------------------------------------------------
struct IHitBoxUser
{
	public:
		virtual CAttachments* GetAttachments() = 0;
		virtual ModelSkeleton GetModelSkeleton() const = 0;
		virtual void SetModelNodeLastHit(ModelNode eModelNode ) = 0;
		virtual LTBOOL UsingHitDetection() const = 0;
		virtual HATTACHMENT GetAttachment() const = 0;
		virtual LTFLOAT ComputeDamageModifier(ModelNode eModelNode) = 0;
		virtual float GetNodeRadius( ModelSkeleton, ModelNode ) = 0;
		virtual void UpdateClientHitBox() = 0;
		virtual CAnimator*	GetAnimator() { return LTNULL; }

#ifdef _TRONBUILD
		// Retail Tron: the users that cover this one. Their nodes can take a shot at the hit box of this user.
		virtual void GetOccluders( std::vector<IHitBoxUser*>& /*aOccluders*/ ) {}
		virtual HOBJECT GetHitBoxObject() const { return LTNULL; }
#endif
};

#endif // __IHITBOXUSER_H__

