// Copyright (c) 2003-2007, Roman Gaikov. All rights reserved.
//--------------------------------------------------------------------------------------------------
// file SoundManager.cpp
// author Roman Gaikov 
//--------------------------------------------------------------------------------------------------
#include "SoundManager.h"
#include "Core/StructUt.h"
#include "nsLib/log.h"

//---------------------------------------------------------
// nsSoundManager::nsSoundManager: 
//---------------------------------------------------------
nsSoundManager::nsSoundManager() :
	m_sndList( 0 )
{

}

//---------------------------------------------------------
// nsSoundManager::LoadSound: 
//---------------------------------------------------------
nsALSound *nsSoundManager::LoadSound( const char *fileName, bool sound3d ) {
    if ( !fileName || !*fileName ) return nullptr;

    Log::Info( "loading sound '%s'", fileName );
    if ( const auto cached = FindSound( fileName ) ) {
        ++cached->m_refCount;
        Log::Info( "found" );
        return cached;
    }

    auto sound = new nsALSound( fileName, sound3d );
    if ( !sound->Reload() ) {
        delete sound;
        return nullptr;
    }
    sound->m_refCount = 1;
    AddToList( &m_sndList, sound );
    Log::Info( "loaded" );
    return sound;
}

//---------------------------------------------------------
// nsSoundManager::FindSound: 
//---------------------------------------------------------
nsALSound* nsSoundManager::FindSound( const char *fileName )
{
	if ( !fileName || !strlen( fileName ) ) return 0;

	for ( nsALSound	*s = m_sndList; s; s = s->next )
	{
		if ( s->m_fileName == fileName )
			return s;
	}
	return 0;	
}

//---------------------------------------------------------
// nsSoundManager::GetSound: 
//---------------------------------------------------------
nsALSound* nsSoundManager::GetSound( const char *fileName )
{
	nsALSound	*s = FindSound( fileName );
	if ( !s )
		s = LoadSound( fileName );
	return s;
}

//---------------------------------------------------------
// nsSoundManager::ReleaseSound: 
//---------------------------------------------------------
void nsSoundManager::ReleaseSound( nsALSound *s )
{
	if ( !s ) return;

	s->m_refCount --;
	if ( s->m_refCount <= 0 )
	{
		DelFromList( &m_sndList, s );
		delete s;
	}
}

//---------------------------------------------------------
// nsSoundManager::ReleaseAll: 
//---------------------------------------------------------
void nsSoundManager::ReleaseAll()
{
	Log::Info("...delete buffers" );
	nsALSound	*s = m_sndList;
	while ( s )
	{
		nsALSound	*del = s;
		s = s->next;
		Log::Debug("...delete sound: %s", del->GetFileName() );
		delete del;
	}
}
