#include "Sound.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <xaudio2.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iostream>
#include <iterator>
#include <vector>

#pragma comment(lib, "xaudio2.lib")
#pragma comment(lib, "ole32.lib")

namespace
{
	// Sfx 순서와 같아야 한다.
	constexpr const char* FILE_NAMES[] = {
		"ui_move", "ui_confirm", "ui_deny",
		"opening",
		"charge_loop", "launch", "mitt",
		"swing", "hit", "hit_perfect", "hit_weak",
		"bounce", "fence", "pocket",
		"call_strike", "call_ball", "strikeout", "out", "walk",
		"firework", "score", "whistle",
		"gameset", "win", "draw",
	};
	static_assert(std::size(FILE_NAMES) == static_cast<std::size_t>(Sfx::Count));

	// 모든 소리 파일은 44.1kHz, 16비트, 모노 PCM이다. 같은 형식이라 재생용 목소리(voice)를 미리 만들어 돌려 쓴다.
	constexpr WORD CHANNELS = 1;
	constexpr DWORD SAMPLE_RATE = 44100;
	constexpr WORD BITS = 16;
	constexpr std::size_t VOICE_COUNT = 24; // 동시에 겹쳐 낼 수 있는 한 번 재생 소리 수
	constexpr float MAX_PITCH = 4.0f;

	struct Scheduled
	{
		double time;
		Sfx id;
		float volume;
		float pitch;
	};

	IXAudio2* engine = nullptr;
	IXAudio2MasteringVoice* master = nullptr;
	bool comInitialized = false;
	std::array<std::vector<BYTE>, static_cast<std::size_t>(Sfx::Count)> clips;
	std::vector<IXAudio2SourceVoice*> voices;
	std::array<IXAudio2SourceVoice*, static_cast<std::size_t>(Sfx::Count)> loops{};
	std::vector<Scheduled> scheduled;

	WAVEFORMATEX clipFormat()
	{
		WAVEFORMATEX format{};
		format.wFormatTag = WAVE_FORMAT_PCM;
		format.nChannels = CHANNELS;
		format.nSamplesPerSec = SAMPLE_RATE;
		format.wBitsPerSample = BITS;
		format.nBlockAlign = CHANNELS * BITS / 8;
		format.nAvgBytesPerSec = SAMPLE_RATE * format.nBlockAlign;
		return format;
	}

	std::uint32_t readU32(const BYTE* p) { return p[0] | p[1] << 8 | p[2] << 16 | static_cast<std::uint32_t>(p[3]) << 24; }
	std::uint16_t readU16(const BYTE* p) { return static_cast<std::uint16_t>(p[0] | p[1] << 8); }

	// RIFF WAV에서 PCM 데이터만 꺼낸다. 형식이 다르면 실패한다.
	bool loadWav(const std::filesystem::path& path, std::vector<BYTE>& samples)
	{
		std::ifstream file(path, std::ios::binary);
		if (!file) return false;
		const std::vector<BYTE> bytes((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
		if (bytes.size() < 12 || std::memcmp(bytes.data(), "RIFF", 4) != 0 || std::memcmp(bytes.data() + 8, "WAVE", 4) != 0)
			return false;

		bool formatOk = false;
		std::size_t offset = 12;
		while (offset + 8 <= bytes.size())
		{
			const BYTE* chunk = bytes.data() + offset;
			const std::uint32_t size = readU32(chunk + 4);
			const std::size_t body = offset + 8;
			if (body + size > bytes.size()) break;
			if (std::memcmp(chunk, "fmt ", 4) == 0 && size >= 16)
			{
				formatOk = readU16(chunk + 8) == WAVE_FORMAT_PCM && readU16(chunk + 10) == CHANNELS
					&& readU32(chunk + 12) == SAMPLE_RATE && readU16(chunk + 22) == BITS;
			}
			else if (std::memcmp(chunk, "data", 4) == 0)
			{
				if (!formatOk) return false;
				samples.assign(bytes.begin() + body, bytes.begin() + body + size);
				return !samples.empty();
			}
			offset = body + size + (size & 1);
		}
		return false;
	}

	IXAudio2SourceVoice* createVoice()
	{
		const WAVEFORMATEX format = clipFormat();
		IXAudio2SourceVoice* voice = nullptr;
		if (FAILED(engine->CreateSourceVoice(&voice, &format, 0, MAX_PITCH))) return nullptr;
		return voice;
	}

	bool submit(IXAudio2SourceVoice* voice, Sfx id, bool loop, float volume, float pitch)
	{
		const std::vector<BYTE>& clip = clips[static_cast<std::size_t>(id)];
		if (clip.empty()) return false;
		XAUDIO2_BUFFER buffer{};
		buffer.AudioBytes = static_cast<UINT32>(clip.size());
		buffer.pAudioData = clip.data();
		buffer.Flags = XAUDIO2_END_OF_STREAM;
		buffer.LoopCount = loop ? XAUDIO2_LOOP_INFINITE : 0;
		voice->SetVolume(std::clamp(volume, 0.0f, 1.0f));
		voice->SetFrequencyRatio(std::clamp(pitch, 1.0f / MAX_PITCH, MAX_PITCH));
		if (FAILED(voice->SubmitSourceBuffer(&buffer))) return false;
		return SUCCEEDED(voice->Start());
	}
}

bool Sound::Init(const std::filesystem::path& soundDirectory)
{
	const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
	comInitialized = SUCCEEDED(com); // 이미 다른 방식으로 초기화돼 있어도(RPC_E_CHANGED_MODE) XAudio2는 쓸 수 있다
	if (FAILED(XAudio2Create(&engine, 0, XAUDIO2_DEFAULT_PROCESSOR)) || FAILED(engine->CreateMasteringVoice(&master)))
	{
		std::cerr << "Sound disabled: no audio device.\n";
		Shutdown();
		return false;
	}

	int loaded = 0;
	for (std::size_t index = 0; index < std::size(FILE_NAMES); ++index)
	{
		const auto path = soundDirectory / (std::string(FILE_NAMES[index]) + ".wav");
		if (loadWav(path, clips[index])) ++loaded;
		else std::cerr << "Could not load sound: " << path.string() << '\n';
	}
	for (std::size_t index = 0; index < VOICE_COUNT; ++index)
	{
		if (IXAudio2SourceVoice* voice = createVoice()) voices.push_back(voice);
	}
	return loaded > 0 && !voices.empty();
}

void Sound::Shutdown()
{
	for (IXAudio2SourceVoice*& voice : loops)
	{
		if (voice) voice->DestroyVoice();
		voice = nullptr;
	}
	for (IXAudio2SourceVoice* voice : voices) voice->DestroyVoice();
	voices.clear();
	scheduled.clear();
	if (master) master->DestroyVoice();
	master = nullptr;
	if (engine) engine->Release();
	engine = nullptr;
	for (std::vector<BYTE>& clip : clips) clip.clear();
	if (comInitialized) CoUninitialize();
	comInitialized = false;
}

void Sound::Play(Sfx id, float volume, float pitch)
{
	if (!engine || volume <= 0.0f) return;
	// 다 끝난(대기 중인 버퍼가 없는) 목소리를 골라 쓴다. 모두 바쁘면 이번 소리는 건너뛴다.
	for (IXAudio2SourceVoice* voice : voices)
	{
		XAUDIO2_VOICE_STATE state{};
		voice->GetState(&state, XAUDIO2_VOICE_NOSAMPLESPLAYED);
		if (state.BuffersQueued != 0) continue;
		voice->Stop();
		voice->FlushSourceBuffers();
		submit(voice, id, false, volume, pitch);
		return;
	}
}

void Sound::PlayAt(double time, Sfx id, float volume, float pitch)
{
	if (!engine) return;
	scheduled.push_back({time, id, volume, pitch});
}

void Sound::Update(double now)
{
	for (std::size_t index = 0; index < scheduled.size();)
	{
		if (scheduled[index].time <= now)
		{
			const Scheduled due = scheduled[index];
			scheduled.erase(scheduled.begin() + static_cast<std::ptrdiff_t>(index));
			Play(due.id, due.volume, due.pitch);
		}
		else ++index;
	}
}

void Sound::ClearScheduled()
{
	scheduled.clear();
}

void Sound::SetLoop(Sfx id, bool on, float volume, float pitch)
{
	if (!engine) return;
	IXAudio2SourceVoice*& voice = loops[static_cast<std::size_t>(id)];
	if (!on)
	{
		if (voice)
		{
			voice->DestroyVoice();
			voice = nullptr;
		}
		return;
	}
	if (voice)
	{
		voice->SetVolume(std::clamp(volume, 0.0f, 1.0f));
		voice->SetFrequencyRatio(std::clamp(pitch, 1.0f / MAX_PITCH, MAX_PITCH));
		return;
	}
	voice = createVoice();
	if (voice && !submit(voice, id, true, volume, pitch))
	{
		voice->DestroyVoice();
		voice = nullptr;
	}
}

void Sound::StopLoops()
{
	for (std::size_t index = 0; index < loops.size(); ++index) SetLoop(static_cast<Sfx>(index), false);
}
