#pragma once

#include <filesystem>

//--- 효과음 (Windows 내장 XAudio2로 여러 소리를 겹쳐 재생한다)
// 소리 파일은 Tools/make_sounds.py가 만들고, 빌드하면 실행 파일 옆 Assets/Sounds로 복사된다.
// 소리 장치가 없거나 파일이 빠져도 게임은 그대로 돌아가고 소리만 나지 않는다.
enum class Sfx
{
	UiMove, UiConfirm, UiDeny,
	Opening,
	ChargeLoop, Launch, Mitt,
	Swing, Hit, HitPerfect, HitWeak,
	Bounce, Fence, Pocket,
	CallStrike, CallBall, StrikeOut, Out, Walk,
	Firework, Score, Whistle,
	GameSet, Win, Draw,
	Count
};

namespace Sound
{
	bool Init(const std::filesystem::path& soundDirectory);
	void Shutdown();

	// 한 번 재생한다. volume은 0~1, pitch는 1이 원래 높이 (2면 한 옥타브 위).
	void Play(Sfx id, float volume = 1.0f, float pitch = 1.0f);

	// 경기 시계(gameTime) 기준 time에 재생하도록 예약한다. 일시정지 동안에는 시계와 함께 멈춘다.
	void PlayAt(double time, Sfx id, float volume = 1.0f, float pitch = 1.0f);
	// 예약된 소리 중 시각이 된 것을 재생한다. 메인 루프에서 매 프레임 부른다.
	void Update(double now);
	void ClearScheduled();

	// 반복 소리(ChargeLoop)를 켜고 끈다. 켜진 동안 다시 부르면 음량·높이만 바꾼다.
	void SetLoop(Sfx id, bool on, float volume = 1.0f, float pitch = 1.0f);
	void StopLoops();
}
