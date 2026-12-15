#pragma once

#include <xaudio2.h>
#pragma comment(lib, "xaudio2.lib")
#include "../Core/Component.h"


class Audio : public Component
{
private:
	static IXAudio2*				s_xAudio;
	static IXAudio2MasteringVoice*	s_masteringVoice;

	IXAudio2SourceVoice*	sourceVoice_{};
	BYTE*					soundData_{};

	int						length_{};
	int						playLength_{};


public:
	static bool InitMaster();
	static void UninitMaster();

	using Component::Component;

	void Uninit() override;

	bool Load(const char* fileName);
	void Play(bool Loop = false);
	void Stop();


};

