// WeaponChooser.h: interface for the CWeaponChooser class.
//
//////////////////////////////////////////////////////////////////////

#if !defined(_WEAPONCHOOSER_H_)
#define _WEAPONCHOOSER_H_

#if _MSC_VER > 1000
#pragma once
#endif // _MSC_VER > 1000

#include "ltguimgr.h"
#include "Timer.h"

class CWeaponChooser
{
public:
	CWeaponChooser();
	virtual ~CWeaponChooser();

	void	Init();
	void	Term();

#ifdef _TRONBUILD
	// nClass is the weapon class plus one, as retail: 1 is any class.
#endif
    bool	Open(uint8 nClass);
	void	Close();
    bool	IsOpen()    {return m_bIsOpen;}

	void	NextWeapon(uint8 nClass);
	void	PrevWeapon();
	void	EndAutoSwitch(bool bNextWeaponKey = true);

	void	Update();

    uint8   GetCurrentSelection() {return m_nWeapon;}
    uint8   GetCurrentClass() {return m_nClass;}

private:

	uint8			m_nWeapon;
	uint8			m_nClass;
    bool			m_bIsOpen;

#ifdef _TRONBUILD
	// Retail: the available weapons when the chooser opens, with their classes.
	enum { kMaxListWeapons = 100 };
	uint8			m_aListWeapon[kMaxListWeapons];
	uint8			m_aListClass[kMaxListWeapons];
	int				m_nListCount;
	int				m_nListIndex;

	void			BuildList();
	void			SelectListWeapon();
#endif

	CTimer		m_NextWeaponKeyDownTimer;
	CTimer		m_PrevWeaponKeyDownTimer;
	CTimer		m_AutoSwitchTimer;
	CTimer		m_AutoCloseTimer;
};

class CAmmoChooser
{
public:
	CAmmoChooser();
	virtual ~CAmmoChooser();

	void	Init();
	void	Term();

    bool	Open();
	void	Close();
    bool	IsOpen()    {return m_bIsOpen;}

	void	NextAmmo();
	void	EndAutoSwitch();

	void	Update();

    uint8   GetCurrentSelection() {return m_nAmmo;}

private:
	uint8			m_nAmmo;
    bool			m_bIsOpen;

	CTimer		m_NextAmmoKeyDownTimer;
	CTimer		m_AutoSwitchTimer;
	CTimer		m_AutoCloseTimer;

};

#endif // !defined(_WEAPONCHOOSER_H_)
