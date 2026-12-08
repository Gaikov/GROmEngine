// Copyright (c) 2003-2007, Roman Gaikov. All rights reserved.
//--------------------------------------------------------------------------------------------------
// file SoundManager.h
// author Roman Gaikov
//--------------------------------------------------------------------------------------------------
#pragma once

#include "ALSound.h"

class nsSoundManager
{
public:
	nsSoundManager();

    nsALSound *LoadSound( const char *fileName, bool sound3d = true );
	
	//��� ������������
	nsALSound*	GetSound( const char *fileName );
	void		ReleaseSound( nsALSound *s );
	void		ReleaseAll();

private:
    nsALSound *FindSound( const char *fileName );
	nsALSound	*m_sndList;
};
