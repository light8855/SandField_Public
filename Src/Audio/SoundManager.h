#pragma once
#include <map>
#include <memory>
#include <string>
#include "Audio.h"
#include <Windows.h>
#include <unordered_set>

class SoundManager
{
private:
	std::map<std::string, Audio*> audioMap_;
	std::unordered_set<std::string> missingPlayLogged_;

	SoundManager() = default;
	~SoundManager() { Uninit(); }

public:
	static SoundManager& Instance()
	{
		static SoundManager instance;
		return instance;
	}

	void Uninit()
	{
		for (auto& pair : audioMap_)
		{
			if (pair.second)
			{
				pair.second->Uninit();
				delete pair.second;
			}
		}
		audioMap_.clear();
	}

	void Load(std::string name, const char* path)
	{
		if (audioMap_.count(name) > 0) return;
		// SoundManagerが所有するAudioはGameObjectに属さない。
		auto audio = std::make_unique<Audio>(nullptr);
		if (!audio->Load(path))
		{
#ifdef _DEBUG
			std::string msg = "[SoundManager] Audio unavailable. name=" + name + " path=" + (path ? path : "(null)") + "\n";
			OutputDebugStringA(msg.c_str());
#endif
			return;
		}
		audioMap_.emplace(name, audio.get());
		audio.release();
	}

	void Play(std::string name, bool loop = false)
	{
		if (audioMap_.count(name) > 0)
		{
			audioMap_[name]->Play(loop);
		}
		else
		{
			// 未ロード名は無音になって気づきにくいので、最初の1回だけログを出す
			if (missingPlayLogged_.insert(name).second)
			{
#ifdef _DEBUG
				std::string msg = "[SoundManager] Play requested but not loaded. name=" + name + "\n";
				OutputDebugStringA(msg.c_str());
#endif
			}
		}
	}

	void Stop(std::string name)
	{
		if (audioMap_.count(name) > 0)
		{
			audioMap_[name]->Stop();
		}
	}

	void StopAll()
	{
		for (auto& pair : audioMap_)
		{
			if (pair.second)
			{
				pair.second->Stop();
			}
		}
	}
};

