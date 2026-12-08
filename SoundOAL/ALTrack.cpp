// Copyright (c) 2003-2007, Roman Gaikov. All rights reserved.
//--------------------------------------------------------------------------------------------------
// file ALTrack.cpp
// author Roman Gaikov 
//--------------------------------------------------------------------------------------------------
#include "ALTrack.h"
#include "OALUtils.h"
#include "SourceManager.h"
#include "nsLib/log.h"


//---------------------------------------------------------
// nsALTrack::nsALTrack: 
//---------------------------------------------------------
nsALTrack::nsALTrack() :
	m_src( 0 ),
	m_freq( 0 ),
	m_fmt( 0 ),
	m_refCount( 0 ),
	m_volume( 1 )
{
	m_alBuff[0] = m_alBuff[1] = m_alBuff[2] = 0;
}

//---------------------------------------------------------
// nsALTrack::~nsALTrack: 
//---------------------------------------------------------
nsALTrack::~nsALTrack() {
    Stop(false);
    if (m_alBuff[0]) alDeleteBuffers(MAX_BUFFERS, m_alBuff);
}

//---------------------------------------------------------
// nsALTrack::IsPlaying: 
//---------------------------------------------------------
bool nsALTrack::IsPlaying()
{
	if ( m_src )
	{
		ALint	state;
		alGetSourcei( m_src->GetSource(), AL_SOURCE_STATE, &state );

		return ( state != AL_INITIAL && state != AL_STOPPED );
	}

	return false;
}

//---------------------------------------------------------
// nsALTrack::GetPos: 
//---------------------------------------------------------
uint nsALTrack::GetPos()
{
	return m_ogg.Tell();
}

//---------------------------------------------------------
// nsALTrack::SetPos: 
//---------------------------------------------------------
void nsALTrack::SetPos( uint pos )
{
	m_ogg.Seek( (long)pos );
}

//---------------------------------------------------------
// nsALTrack::Load: 
//---------------------------------------------------------
bool nsALTrack::Load( const char *fileName )
{
	if ( !fileName || !strlen( fileName ) ) return false;

	ALenum	code;
	Log::Info("loading track '%s'", fileName );
	
	if (!m_ogg.StartReading(fileName, true)) return false;

	alGenBuffers( MAX_BUFFERS, m_alBuff );
	if ( code = alGetError() )
	{
		AL_PrintError( "alGenBuffers", code );
		return false;
	}

	m_fileName = fileName;
	return true;
}

//---------------------------------------------------------
// nsALTrack::Play: 
//---------------------------------------------------------
bool nsALTrack::Play( nsSource *src )
{
	ALenum	code;

	const auto vi = m_ogg.GetVorbisInfo();
    if (!vi) return false;
    m_fmt = vi->channels == 2 ? AL_FORMAT_STEREO16 : AL_FORMAT_MONO16;
	m_freq = vi->rate;

	for ( int i = 0; i < MAX_BUFFERS; i++ )
	{
		uint	size;
		void	*data = GetOGGBuff( size );
		if (!data) return false;
		
		alBufferData( m_alBuff[i], m_fmt, data, size, m_freq );
		if ( code = alGetError() )
		{
			AL_PrintError( "alBufferData", code );
			return false;
		}
	}

	m_src = src;
    m_src->BindTrack(this);
	ALuint	alSrc = m_src->GetSource();
	alSourcei( alSrc, AL_BUFFER, 0 );
	alSourcei( alSrc, AL_LOOPING, AL_FALSE );
	alSourcei( alSrc, AL_SOURCE_RELATIVE, AL_TRUE );

	alSourceQueueBuffers( alSrc, MAX_BUFFERS, m_alBuff );
	if ( code = alGetError() )
	{
		AL_PrintError( "alSourceQueueBuffers", code );
        Stop(false);
		return false;
	}
	
	alSourcePlay( alSrc );
	if ( code = alGetError() )
	{
		AL_PrintError( "alSourcePlay", code );
        Stop(false);
		return false;
	}

	return true;
}

//---------------------------------------------------------
// nsALTrack::Stop: 
//---------------------------------------------------------
void nsALTrack::Stop(bool pause) {
    if (!m_src) return;

    const auto source = m_src->GetSource();
    alSourceStop(source);
    if (const auto error = alGetError()) AL_PrintError("alSourceStop", error);
    alSourcei(source, AL_BUFFER, 0);
    if (const auto error = alGetError()) AL_PrintError("alSourcei AL_BUFFER", error);

    if (!pause) m_ogg.Seek(0);
    m_src->BindTrack(nullptr);
    m_src = nullptr;
}

//---------------------------------------------------------
// nsALTrack::UpdatePlaySources: 
//---------------------------------------------------------
void nsALTrack::UpdatePlaySources()
{
	ALenum	code;
	if ( !m_src ) return;
	
	//processing buffers
	ALint	processed;
	ALuint	src = m_src->GetSource();
	alGetSourcei( src, AL_BUFFERS_PROCESSED, &processed );
	if ( code = alGetError() )
	{
		AL_PrintError( "alGetSourcei", code );
		return;
	}

	bool play_src = ( processed == MAX_BUFFERS );

	while ( processed )
	{
		ALuint	buff = 0;
		alSourceUnqueueBuffers( src, 1, &buff );
		//log_printf( PRN_ALL, "buff ret: %i\n", buff );
		if ( code = alGetError() )
		{
			AL_PrintError( "alSourceUnqueueBuffers", code );
			return;
		}

		uint size;
		void *data = GetOGGBuff( size );
		
        if (!data) {
            Stop(false);
            return;
        }
        alBufferData(buff, m_fmt, data, size, m_freq);
        if (const auto error = alGetError()) {
            AL_PrintError("alBufferData", error);
            Stop(false);
            return;
        }

		alSourceQueueBuffers( src, 1, &buff );
		if ( code = alGetError() )
		{
			AL_PrintError( "alSourceQueueBuffers", code );
			return;
		}

		processed --;
	}

	if ( play_src )
	{
		Log::Warning("need more music buffers (curr: %i)", MAX_BUFFERS );
		alSourcePlay( src );
	}
}

//---------------------------------------------------------
// nsALTrack::GetOGGBuff: 
//---------------------------------------------------------
void* nsALTrack::GetOGGBuff( uint &size )
{
	static char	buff[READ_SIZE];
    size = 0;

	long	read_size = READ_SIZE;
	char	*block = buff;
	while ( read_size )
	{
		long	ret_size = read_size;
		if (m_ogg.Read(block, ret_size) == OGG_ERROR || ret_size <= 0) return nullptr;
		block += ret_size;
		read_size -= ret_size;
	}

	size = READ_SIZE;
	return buff;
}
