
#include "../main.h"
#include "Audio.h"
#include <climits>
#include <cstdio>
#include <memory>
#include <new>

IXAudio2*				Audio::s_xAudio = nullptr;
IXAudio2MasteringVoice*	Audio::s_masteringVoice = nullptr;

bool Audio::InitMaster()
{
	if (s_masteringVoice) return true;

	// COM は WinMain が所有する。出力デバイスがない環境では無音で起動できる。
	if (FAILED(XAudio2Create(&s_xAudio, 0)) ||
		FAILED(s_xAudio->CreateMasteringVoice(&s_masteringVoice)))
	{
		UninitMaster();
		OutputDebugStringA("Audio output unavailable; continuing without sound.\n");
		return false;
	}
	return true;
}

void Audio::UninitMaster()
{
	if (s_masteringVoice)
	{
		s_masteringVoice->DestroyVoice();
		s_masteringVoice = nullptr;
	}

	if (s_xAudio)
	{
		s_xAudio->Release();
		s_xAudio = nullptr;
	}
}

bool Audio::Load(const char* fileName)
{
	if (!s_xAudio || !s_masteringVoice || !fileName || !*fileName) return false;

	struct WaveFile
	{
		HMMIO handle;
		~WaveFile() { if (handle) mmioClose(handle, 0); }
	};
	WaveFile file{mmioOpenA(const_cast<char*>(fileName), nullptr, MMIO_READ)};
	if (!file.handle) return false;

	MMCKINFO riff{}, format{}, dataChunk{};
	riff.fccType = mmioFOURCC('W', 'A', 'V', 'E');
	format.ckid = mmioFOURCC('f', 'm', 't', ' ');
	dataChunk.ckid = mmioFOURCC('d', 'a', 't', 'a');
	if (mmioDescend(file.handle, &riff, nullptr, MMIO_FINDRIFF) != MMSYSERR_NOERROR ||
		mmioDescend(file.handle, &format, &riff, MMIO_FINDCHUNK) != MMSYSERR_NOERROR ||
		format.cksize < sizeof(PCMWAVEFORMAT))
		return false;

	WAVEFORMATEX wfx{};
	// 同梱WAVはPCM。追加の書式データが必要なコーデックは渡さない。
	const LONG formatBytes = format.cksize >= sizeof(wfx) ? sizeof(wfx) : sizeof(PCMWAVEFORMAT);
	if (mmioRead(file.handle, reinterpret_cast<char*>(&wfx), formatBytes) != formatBytes ||
		wfx.cbSize != 0 || (wfx.wFormatTag != WAVE_FORMAT_PCM && wfx.wFormatTag != WAVE_FORMAT_IEEE_FLOAT) ||
		!wfx.nChannels || !wfx.nSamplesPerSec || !wfx.wBitsPerSample || !wfx.nBlockAlign ||
		UINT32(wfx.nChannels)*wfx.wBitsPerSample != UINT32(wfx.nBlockAlign)*8u ||
		mmioAscend(file.handle, &format, 0) != MMSYSERR_NOERROR ||
		mmioDescend(file.handle, &dataChunk, &riff, MMIO_FINDCHUNK) != MMSYSERR_NOERROR ||
		!dataChunk.cksize || dataChunk.cksize > LONG_MAX || dataChunk.cksize % wfx.nBlockAlign != 0)
		return false;

	// 壊れたヘッダーのサイズで確保しないよう、実ファイルの残りと照合してから読む。
	const LONG dataStart = mmioSeek(file.handle, 0, SEEK_CUR);
	const LONG fileEnd = mmioSeek(file.handle, 0, SEEK_END);
	if (dataStart < 0 || fileEnd < dataStart || dataChunk.cksize > static_cast<DWORD>(fileEnd-dataStart) ||
		mmioSeek(file.handle, dataStart, SEEK_SET) != dataStart)
		return false;
	const LONG dataBytes = static_cast<LONG>(dataChunk.cksize);
	std::unique_ptr<BYTE[]> samples(new (std::nothrow) BYTE[dataBytes]);
	if (!samples || mmioRead(file.handle, reinterpret_cast<char*>(samples.get()), dataBytes) != dataBytes)
		return false;

	IXAudio2SourceVoice* voice = nullptr;
	if (FAILED(s_xAudio->CreateSourceVoice(&voice, &wfx))) return false;

	Uninit();
	sourceVoice_ = voice;
	soundData_ = samples.release();
	length_ = dataBytes;
	playLength_ = dataBytes / wfx.nBlockAlign;
	return true;
}

void Audio::Uninit()
{
	if (sourceVoice_)
	{
		sourceVoice_->Stop();
		sourceVoice_->DestroyVoice();
		sourceVoice_ = nullptr;
	}

	delete[] soundData_;
	soundData_ = nullptr;
	length_ = 0;
	playLength_ = 0;
}

void Audio::Play(bool Loop)
{
	if (!sourceVoice_) return;
	sourceVoice_->Stop();
	sourceVoice_->FlushSourceBuffers();

	// バッファ設定
	XAUDIO2_BUFFER bufinfo;

	memset(&bufinfo, 0x00, sizeof(bufinfo));
	bufinfo.AudioBytes = length_;
	bufinfo.pAudioData = soundData_;
	bufinfo.PlayBegin = 0;
	bufinfo.PlayLength = playLength_;

	// ループ設定
	if (Loop)
	{
		bufinfo.LoopBegin = 0;
		bufinfo.LoopLength = playLength_;
		bufinfo.LoopCount = XAUDIO2_LOOP_INFINITE;
	}

	if (SUCCEEDED(sourceVoice_->SubmitSourceBuffer(&bufinfo, 0)))
		sourceVoice_->Start();
}

void Audio::Stop()
{
	if (sourceVoice_)
	{
		sourceVoice_->Stop(0);
		sourceVoice_->FlushSourceBuffers();
	}
}


