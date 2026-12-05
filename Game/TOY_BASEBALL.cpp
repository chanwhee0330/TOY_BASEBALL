#include <Windows.h>
#include <GL/glew.h>
#include <GLFW/glfw3.h>

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

#include "Ball.h"
#include "Batter.h"
#include "Mesh.h"
#include "Pitcher.h"
#include "PitchingMachine.h"
#include "Player.h"
#include "Sound.h"
#include "Teams.h"
#include "Texture.h"

//--- 셰이더, 출력 함수
std::string filetobuf(const std::filesystem::path& filePath);
GLuint make_shader(GLenum type, const std::filesystem::path& filePath);
GLuint make_shaderProgram(const std::filesystem::path& programDirectory);
GLvoid drawScene(double now, int stance);
bool initShadowMap();
void drawShadowCasters(const glm::mat4& viewProjection, double now, int stance);
void keyCallback(GLFWwindow* window, int key, int scancode, int action, int mods);
void mouseButtonCallback(GLFWwindow* window, int button, int action, int mods);
void drawLobby(double now);
void drawGameResult();
void drawPauseMenu();
bool cursorOnPlayButton(GLFWwindow* window, const glm::vec4& button);

GLint width = 1200;
GLint height = 800;
GLuint shaderProgramID = 0;

// 메뉴를 보는 시간은 경기 시계에서 제외해 공·스윙·주루·연출을 함께 멈춘다.
bool pauseMenuOpen = false;
double pauseStartedAt = 0.0;
double pausedDuration = 0.0;
int pauseMenuSelection = 0;
int pausedStance = 0;

double gameTime()
{
	return (pauseMenuOpen ? pauseStartedAt : glfwGetTime()) - pausedDuration;
}

void closePauseMenu()
{
	if (!pauseMenuOpen) return;
	pausedDuration += glfwGetTime() - pauseStartedAt;
	pauseMenuOpen = false;
}

//--- 팀 선택 (제안서: 타이틀 화면에서 팀을 고른다)
// 1P는 빨강 쪽(먼저 수비하는 홈 팀)이라 홈 유니폼, 2P는 파랑 쪽(먼저 공격하는 원정 팀)이라 원정 유니폼을 입는다.
std::vector<Team> teams;
bool choosingTeams = false;
bool inLobby = true;
bool teamSelectionAvailable = false;
int teamChoice[2] = {0, 1}; // 1P, 2P가 고른 팀 번호
constexpr float teamLogoAspect = 490.0f / 580.0f;
Mesh uiQuad;
GLuint uiTitle = 0, uiHelp = 0, uiLabel1P = 0, uiLabel2P = 0;
GLuint lobbyTitle = 0, lobbyPlayLabel = 0;
GLuint openingVsLabel = 0;
GLuint broadcastCountLabels = 0;
void drawTeamSelect();
void applyTeamUniforms();
Mesh stadium;
Mesh lobbyTable;
const char* const resultModels[] = {
	"result_out.obj", "result_single.obj", "result_double.obj", "result_triple.obj", "result_home_run.obj",
	"result_walk.obj", "result_ball.obj", "result_strike.obj", "result_strike_out.obj"
};
Mesh scoreboardResults[std::size(resultModels)];
constexpr std::string_view scoreCharacters = "0123456789RHEB-";
Mesh scoreGlyphs[scoreCharacters.size()];
constexpr int matchInnings = 3;
struct TeamScore
{
	int inningRuns[matchInnings]{};
	int runs = 0;
	int hits = 0;
	int errors = 0;
	int walks = 0;
};
TeamScore teamScores[2]; // 빨강, 파랑
int halfInning = 0;
bool matchFinished = false;
double matchFinishedAt = 0.0;
double celebrationStartAt = 0.0;
double resultScreenAt = 0.0;
constexpr double gameOverDuration = 1.0;
constexpr double celebrationDuration = 3.0;
// 0은 마운드, 1~4는 끝내기 타격으로 도달한 루.
int celebrationBase = -1;
double scoreShownAt = -10.0;
double scoreDisplayDuration = 2.0;
constexpr double runScoreDuration = 0.5;
constexpr double runScoreDisplayDuration = 1.0;
double lastRunAt = -10.0;
constexpr int walkResult = 5;
constexpr int ballResult = 6;
constexpr int strikeResult = 7;
constexpr int strikeOutResult = 8;
constexpr double pitchCallDisplayDuration = 1.25;
constexpr int lampOffsets[] = {0, 3, 5};
constexpr int lampCounts[] = {3, 2, 2};
const char* const lampNames[] = {"ball", "strike", "out"};
Mesh countLamps[7];
int countByRow[3]{};
bool swungAtPitch = false;
Mesh occupiedBaseIndicators[3];
int displayedResult = -1;
double resultShownAt = 0.0;
Mesh fielder;
Mesh blueFielder;
Mesh outPocket;
Mesh runner;
Mesh redRunner;
Mesh fireworkSpark;
bool redBatting = false;
constexpr double changeLeadIn = 0.45;
constexpr double changeRunTime = 2.7;
constexpr double changeDuration = changeLeadIn + 2 * changeRunTime;
double changeStart = -changeDuration;
double openingUntil = 0.0;
constexpr double batterEntranceDuration = 0.85;
double batterEntranceAt = -batterEntranceDuration;
double patrolPause = 0.0;

bool changingSides(double now)
{
	return now - changeStart < changeDuration;
}
Pitcher pitcher;
PitchingMachine pitchingMachine;
Batter batter;
Ball ball;

const glm::vec3 bases[] = {
	{0, 0.12f, 0}, {6.14f, 0.13f, -6.36f}, {0, 0.13f, -12.73f},
	{-6.14f, 0.13f, -6.36f}, {0, 0.12f, 0}
};
constexpr double secondsPerBase = 1.25;
struct BaseRunner
{
	int startBase;
	int destination;
	bool scored = false;
};

std::vector<BaseRunner> baseRunners;
std::vector<BaseRunner> retiringRunners;
double runnerStart = 0.0;
bool resultApplied = false;
float fieldViewBlend = 0.0f;
constexpr float cameraTransitionTime = 0.45f;

bool runnerMoving(double now)
{
	// 마지막에 추가된 타자 주자가 가장 많은 루를 달린다.
	return !baseRunners.empty() && now - runnerStart < baseRunners.back().destination * secondsPerBase;
}

constexpr float walkZoomInTime = 0.55f;
constexpr float walkFaceHoldTime = 0.5f;
constexpr float walkZoomOutTime = 0.5f;

bool showingWalkCloseup(double now)
{
	return displayedResult == walkResult
		&& now - runnerStart < walkZoomInTime + walkFaceHoldTime + walkZoomOutTime;
}

void drawHomeRunFireworks(const glm::mat4& viewProjection, double elapsed)
{
	const glm::vec3 centers[] = {{-9, 9, -20}, {8, 10, -22}, {0, 13, -26}, {-6, 11, -24}, {7, 12, -20}};
	const glm::vec3 colors[] = {{1, 0.38f, 0.2f}, {0.3f, 0.73f, 1}, {1, 0.85f, 0.25f},
		{1, 0.38f, 0.72f}, {0.45f, 1, 0.58f}};
	const GLint colorLocation = glGetUniformLocation(shaderProgramID, "sparkColor");
	for (std::size_t burst = 0; burst < std::size(centers); ++burst)
	{
		const float age = static_cast<float>(elapsed - 0.32 - burst * 0.78);
		if (age < 0.0f || age >= 1.3f) continue;
		const float fade = 1.0f - glm::smoothstep(0.65f, 1.3f, age);
		glUniform3fv(colorLocation, 1, glm::value_ptr(colors[burst] * fade));
		constexpr int sparkCount = 26;
		for (int index = 0; index < sparkCount; ++index)
		{
			const float y = 1.0f - 2.0f * (index + 0.5f) / sparkCount;
			const float ring = std::sqrt(1.0f - y * y);
			const float angle = index * 2.399963f + static_cast<float>(burst);
			const glm::vec3 direction(ring * std::cos(angle), y, ring * std::sin(angle));
			const glm::vec3 position = centers[burst] + direction * (0.35f + 4.6f * age)
				- glm::vec3(0, 1.55f * age * age, 0);
			drawMesh(shaderProgramID, fireworkSpark, placeOnField(position, 0.0f, 0.42f * fade), viewProjection);
		}
	}
	glUniform3f(colorLocation, 0, 0, 0);
}

void drawSurprisedPitcher(const glm::mat4& viewProjection)
{
	const GLint colorLocation = glGetUniformLocation(shaderProgramID, "sparkColor");
	const auto feature = [&](const glm::vec3& offset, const glm::vec3& size, const glm::vec3& color)
	{
		const glm::vec3 position = pitcher.Position() + PLAYER_SCALE * offset;
		const glm::mat4 model = glm::scale(glm::translate(glm::mat4(1.0f), position), PLAYER_SCALE * size);
		glUniform3fv(colorLocation, 1, glm::value_ptr(color));
		drawMesh(shaderProgramID, fireworkSpark, model, viewProjection);
	};
	const glm::vec3 dark(0.13f, 0.045f, 0.035f);
	for (float side : {-1.0f, 1.0f})
	{
		feature({side * 0.105f, 1.785f, 0.301f}, {0.24f, 0.105f, 0.32f}, {1.0f, 0.95f, 0.86f});
		feature({side * 0.105f, 1.79f, 0.328f}, {0.095f, 0.055f, 0.17f}, dark);
	}
	feature({0, 1.63f, 0.257f}, {0.16f, 0.115f, 0.22f}, dark);
	// 모자챙 옆 관자놀이에 파란 물방울과 반사광을 붙인다.
	feature({0.255f, 1.83f, 0.222f}, {0.10f, 0.23f, 0.085f}, {0.22f, 0.70f, 0.97f});
	feature({0.265f, 1.85f, 0.245f}, {0.035f, 0.085f, 0.035f}, {0.85f, 0.97f, 1.0f});
	glUniform3f(colorLocation, 0, 0, 0);
}

void advanceRunners(int awardedBases, double now, bool walk = false)
{
	std::erase_if(baseRunners, [](const BaseRunner& runner) { return runner.destination == 4; });
	int forcedThrough = 0;
	if (walk)
	{
		bool occupied[4]{};
		for (const BaseRunner& runner : baseRunners) occupied[runner.destination] = true;
		while (forcedThrough < 3 && occupied[forcedThrough + 1]) ++forcedThrough;
	}
	for (BaseRunner& runner : baseRunners)
	{
		runner.startBase = runner.destination;
		if (!walk || runner.startBase <= forcedThrough)
			runner.destination = std::min(runner.startBase + awardedBases, 4);
	}
	baseRunners.push_back({0, awardedBases});
	runnerStart = now;
	batterEntranceAt = now + awardedBases * secondsPerBase;
	if (walk)
		batterEntranceAt = std::max(batterEntranceAt, now + walkZoomInTime + walkFaceHoldTime + walkZoomOutTime);
}

void finishMatch(double now)
{
	matchFinished = true;
	matchFinishedAt = now;
	celebrationStartAt = celebrationBase > 0
		? std::max(now, runnerStart + celebrationBase * secondsPerBase) : now;
	resultScreenAt = celebrationStartAt + (celebrationBase >= 0 ? celebrationDuration : 0.0) + gameOverDuration;
	Sound::PlayAt(resultScreenAt - gameOverDuration, Sfx::GameSet);
	Sound::PlayAt(resultScreenAt, teamScores[0].runs == teamScores[1].runs ? Sfx::Draw : Sfx::Win);
	glfwSetWindowTitle(glfwGetCurrentContext(), "TOY BASEBALL - Final score");
}

void recordOut(double now)
{
	if (++countByRow[2] == 3)
	{
		countByRow[2] = 0;
		retiringRunners = baseRunners;
		baseRunners.clear();
		++halfInning;
		if (halfInning == matchInnings * 2 - 1 && teamScores[0].runs > teamScores[1].runs)
		{
			celebrationBase = 0;
			finishMatch(now);
			return;
		}
		if (halfInning == matchInnings * 2)
		{
			finishMatch(now);
			return;
		}
		changeStart = now;
		patrolPause += changeDuration;
		Sound::PlayAt(now + 0.6, Sfx::Whistle);
		scoreShownAt = now;
		scoreDisplayDuration = 2.0;
		redBatting = !redBatting;
		batter.ResetSwing();
		batterEntranceAt = now - batterEntranceDuration;
		pitchingMachine.SetKeys(redBatting ? PITCH_KEYS_2P : PITCH_KEYS_1P);
		glfwSetWindowTitle(glfwGetCurrentContext(),
		    redBatting ? "TOY BASEBALL - Red batting" : "TOY BASEBALL - Blue batting");
	}
	else
		batterEntranceAt = now;
}

TeamScore& battingScore()
{
	return teamScores[redBatting ? 0 : 1];
}

void recordRuns(double now)
{
	TeamScore& score = battingScore();
	const int inning = halfInning / 2;
	const bool finalHomeAtBat = redBatting && halfInning == matchInnings * 2 - 1;
	for (BaseRunner& runner : baseRunners)
	{
		if (runner.destination != 4 || runner.scored
			|| now - runnerStart < (4 - runner.startBase) * secondsPerBase) continue;
		runner.scored = true;
		++score.runs;
		++score.inningRuns[inning];
		Sound::Play(Sfx::Score);
		scoreShownAt = now;
		scoreDisplayDuration = runScoreDisplayDuration;
		lastRunAt = now;
		if (finalHomeAtBat && score.runs > teamScores[1].runs)
		{
			if (displayedResult >= 1 && displayedResult <= 4)
				celebrationBase = displayedResult;
			// 끝내기 홈런은 아직 도착하지 않은 주자와 타자의 득점도 모두 인정된다.
			if (displayedResult == 4)
			{
				for (BaseRunner& remaining : baseRunners)
				{
					if (remaining.destination != 4 || remaining.scored) continue;
					remaining.scored = true;
					++score.runs;
					++score.inningRuns[inning];
				}
			}
			finishMatch(now);
			return;
		}
	}
}

void drawRunningFigure(const glm::mat4& viewProjection, bool red, glm::vec3 position,
	const glm::vec3& direction, double elapsed, bool moving)
{
	const float yaw = glm::degrees(std::atan2(direction.x, direction.z));
	const float tilt = moving ? 12.0f * std::sin(26.0f * static_cast<float>(elapsed)) : 0.0f;
	position.y += 0.55f * PLAYER_SCALE * std::abs(std::sin(glm::radians(tilt)));
	const glm::mat4 model = glm::rotate(placeOnField(position, yaw, PLAYER_SCALE),
		glm::radians(tilt), glm::vec3(0, 0, 1));
	drawMesh(shaderProgramID, red ? redRunner : runner, model, viewProjection);
}

glm::vec3 runnerPosition(const BaseRunner& runner, double elapsed)
{
	const float progress = static_cast<float>(std::min(runner.startBase + elapsed / secondsPerBase,
		static_cast<double>(runner.destination)));
	const int leg = std::min(static_cast<int>(progress), runner.destination - 1);
	return glm::mix(bases[leg], bases[leg + 1], progress - leg);
}

void drawRunner(const glm::mat4& viewProjection, double now, const BaseRunner& baseRunner)
{
	const double elapsed = now - runnerStart;
	const bool moving = elapsed < (baseRunner.destination - baseRunner.startBase) * secondsPerBase;
	if (baseRunner.destination == 4 && !moving) return;
	const glm::vec3 position = runnerPosition(baseRunner, elapsed);
	const int leg = std::min(baseRunner.startBase + static_cast<int>(elapsed / secondsPerBase),
		baseRunner.destination - 1);
	drawRunningFigure(viewProjection, redBatting, position, bases[leg + 1] - bases[leg], elapsed, moving);
}

void drawRunners(const glm::mat4& viewProjection, double now)
{
	for (const BaseRunner& baseRunner : baseRunners) drawRunner(viewProjection, now, baseRunner);
}

struct FielderPatrol
{
	glm::vec3 center;
	glm::vec3 travel;
	double period;
	double phase;
};

// 발밑 중심 좌표, 왕복 변위, 왕복 주기(초), 시작 위상.
// 내야수는 가까운 1루–2루 또는 3루–2루 베이스라인과 평행하게 움직인다.
const FielderPatrol fielderPatrols[] = {
	{{ 5.4f, 0.04f,  -9.6f}, {0.65f, 0,  0.65f}, 3.7, 0.0}, // 1루수
	{{ 2.9f, 0.04f, -12.1f}, {0.78f, 0,  0.78f}, 4.2, 1.0}, // 2루수
	{{-5.4f, 0.04f,  -9.6f}, {0.65f, 0, -0.65f}, 3.9, 2.4}, // 3루수
	{{-3.8f, 0.04f, -12.1f}, {0.78f, 0, -0.78f}, 4.4, 3.1}, // 유격수
	{{-10.5f, 0.02f, -18.0f}, {1.70f, 0, 0.00f}, 5.1, 0.7}, // 좌익수
	{{  0.0f, 0.02f, -22.7f}, {2.10f, 0, 0.00f}, 5.6, 2.0}, // 중견수
	{{ 10.5f, 0.02f, -18.0f}, {1.70f, 0, 0.00f}, 5.3, 3.7}  // 우익수
};

constexpr float pocketScale = 0.55f;
constexpr float pocketDistance = 1.05f;

struct FielderPose
{
	glm::vec3 position;
	glm::vec3 forward;
	glm::vec3 pocketPosition;
};

FielderPose getFielderPose(const FielderPatrol& patrol, double now)
{
	constexpr double fullTurn = 6.283185307179586;
	const double patrolTime = now - patrolPause + std::max(0.0, changeDuration - (now - changeStart));
	const float offset = static_cast<float>(std::sin(fullTurn * patrolTime / patrol.period + patrol.phase));
	const glm::vec3 position = patrol.center + offset * patrol.travel;
	const glm::vec3 forward = glm::normalize(glm::vec3(-position.x, 0.0f, -position.z));
	return {position, forward, position + pocketDistance * forward + glm::vec3(0.0f, 0.002f, 0.0f)};
}

glm::vec3 dugoutEntrance(bool red)
{
	return {red ? -8.15f : 8.15f, 0.02f, -4.0f};
}

glm::vec3 onDeckCircle(bool red)
{
	return {red ? -4.0f : 4.0f, 0.02f, -0.5f};
}

void drawHomeCelebration(const glm::mat4& viewProjection, double now)
{
	const bool onMound = celebrationBase == 0;
	const glm::vec3 center = onMound ? pitcher.Position() : bases[celebrationBase];
	const float elapsed = static_cast<float>(now - celebrationStartAt);
	const double playElapsed = celebrationStartAt - runnerStart;
	const int lineupSize = onMound ? 1 + static_cast<int>(std::size(fielderPatrols)) : 9;
	for (int player = 0; player < lineupSize; ++player)
	{
		const float angle = glm::two_pi<float>() * (player - 1) / (lineupSize - 1);
		const glm::vec3 radial(std::sin(angle), 0.0f, std::cos(angle));
		const glm::vec3 destination = player == 0 ? center : center + radial * 1.9f;
		glm::vec3 start = dugoutEntrance(true) + glm::vec3(0, 0, 0.32f * (player - 2));
		if (onMound)
		{
			if (player == 0)
				start = pitcher.Position();
			else
				start = getFielderPose(fielderPatrols[player - 1], matchFinishedAt).position;
		}
		else if (player == 0)
			start = runnerPosition(baseRunners.back(), playElapsed);
		else if (static_cast<size_t>(player) < baseRunners.size())
			start = runnerPosition(baseRunners[player - 1], playElapsed);
		else if (static_cast<size_t>(player) == baseRunners.size())
			start = onDeckCircle(true);

		const float runTime = player == 0 ? 0.65f : 1.0f + 0.075f * player;
		const float travel = glm::clamp(elapsed / runTime, 0.0f, 1.0f);
		if (travel < 1.0f && glm::distance(start, destination) > 0.01f)
		{
			drawRunningFigure(viewProjection, true, glm::mix(start, destination, travel),
				destination - start, elapsed, true);
			continue;
		}
		const float cheerTime = std::max(0.0f, elapsed - runTime);
		const float jump = std::abs(std::sin(cheerTime * 7.5f));
		const float yaw = player == 0 ? 15.0f : glm::degrees(std::atan2(-radial.x, -radial.z));
		const auto pose = placeOnField(destination + glm::vec3(0, jump * 0.62f, 0),
			yaw + 14.0f * std::sin(cheerTime * 7.5f), PLAYER_SCALE);
		drawMesh(shaderProgramID, redRunner, pose, viewProjection);
	}
}

bool batterEntering(double now)
{
	return now >= batterEntranceAt && now < batterEntranceAt + batterEntranceDuration;
}

void drawBatterLineup(const glm::mat4& viewProjection, double now, int stance)
{
	if (changingSides(now)) return;
	const glm::vec3 deck = onDeckCircle(redBatting);
	if (batterEntering(now))
	{
		const double elapsed = now - batterEntranceAt;
		const float progress = static_cast<float>(elapsed / batterEntranceDuration);
		const glm::vec3 plate = batter.Position();
		const glm::vec3 dugout = dugoutEntrance(redBatting);
		drawRunningFigure(viewProjection, redBatting, glm::mix(deck, plate, progress), plate - deck, elapsed, true);
		drawRunningFigure(viewProjection, redBatting, glm::mix(dugout, deck, progress), deck - dugout, elapsed, true);
		return;
	}
	drawRunningFigure(viewProjection, redBatting, deck, batter.Position() - deck, 0.0, false);
	if (!runnerMoving(now) && !showingWalkCloseup(now))
		batter.Draw(shaderProgramID, viewProjection, now, stance, redBatting);
}

void drawDugoutRun(const glm::mat4& viewProjection, double now, const glm::vec3& fieldPosition,
	int order, bool offense = false)
{
	const double elapsed = now - changeStart - changeLeadIn;
	const bool leaving = elapsed < changeRunTime;
	const bool red = leaving ? redBatting != offense : redBatting == offense;
	const double legTime = leaving ? elapsed : elapsed - changeRunTime;
	const double delay = order * 0.065;
	const float progress = glm::clamp(static_cast<float>((legTime - delay) / (changeRunTime - delay)), 0.0f, 1.0f);
	// 더그아웃은 빨강이 3루 쪽(-X), 파랑이 1루 쪽(+X)을 쓴다.
	const glm::vec3 dugout = dugoutEntrance(red);
	const glm::vec3 start = leaving ? fieldPosition : dugout;
	const glm::vec3 end = leaving ? dugout : fieldPosition;
	drawRunningFigure(viewProjection, red, glm::mix(start, end, progress),
		end - start, std::max(0.0, legTime - delay), progress > 0 && progress < 1);
}

void drawFielders(const glm::mat4& viewProjection, double now)
{
	int order = 0;
	for (const FielderPatrol& patrol : fielderPatrols)
	{
		const FielderPose pose = getFielderPose(patrol, now);
		const float yaw = glm::degrees(std::atan2(pose.forward.x, pose.forward.z));
		drawMesh(shaderProgramID, outPocket, placeOnField(pose.pocketPosition, yaw, pocketScale), viewProjection);
		if (changingSides(now))
			drawDugoutRun(viewProjection, now, pose.position, order++);
		else
			drawMesh(shaderProgramID, redBatting ? blueFielder : fielder, placeOnField(pose.position, yaw, PLAYER_SCALE), viewProjection);
	}
	if (changingSides(now))
	{
		drawDugoutRun(viewProjection, now, pitcher.Position(), order);
		drawDugoutRun(viewProjection, now, batter.Position(), 0, true);
		const bool leaving = now - changeStart < changeLeadIn + changeRunTime;
		drawDugoutRun(viewProjection, now, onDeckCircle(leaving ? !redBatting : redBatting), 2, true);
		if (now - changeStart < changeLeadIn + changeRunTime)
		{
			int runnerOrder = 1;
			for (const BaseRunner& baseRunner : retiringRunners)
			{
				if (baseRunner.destination <= 3)
					drawDugoutRun(viewProjection, now, bases[baseRunner.destination], runnerOrder++, true);
			}
		}
	}
	else
		pitcher.Draw(shaderProgramID, viewProjection, redBatting);
}

bool ballTouchesCylinder(const glm::vec3& ballPosition, const glm::vec3& base, float radius, float height)
{
	const glm::vec3 relative = ballPosition - base;
	const float horizontalGap = glm::max(0.0f, glm::length(glm::vec2(relative.x, relative.z)) - radius);
	const float verticalGap = relative.y - glm::clamp(relative.y, 0.0f, height);
	return horizontalGap * horizontalGap + verticalGap * verticalGap <= Ball::Radius() * Ball::Radius();
}

bool touchesDefense(const glm::vec3& ballPosition, double now)
{
	for (const FielderPatrol& patrol : fielderPatrols)
	{
		const FielderPose pose = getFielderPose(patrol, now);
		const glm::vec3 arms = pose.position + PLAYER_SCALE * (0.4f * pose.forward + glm::vec3(0, 0.75f, 0));
		if (ballTouchesCylinder(ballPosition, pose.pocketPosition, 1.27f * pocketScale, 0.13f * pocketScale)
			|| ballTouchesCylinder(ballPosition, pose.position, 0.44f * PLAYER_SCALE, 2.205f * PLAYER_SCALE)
			|| ballTouchesCylinder(ballPosition, arms, 0.58f * PLAYER_SCALE, 0.61f * PLAYER_SCALE))
		{
			return true;
		}
	}
	return false;
}

constexpr GLsizei SHADOW_MAP_SIZE = 2048;
GLuint shadowFramebuffer = 0;
GLuint shadowDepthTexture = 0;
// 내야와 외야 양쪽 높은 곳에서 경기장을 비춘다. 첫 조명이 주 그림자를 만든다.
constexpr GLfloat lightPositions[] = {
	-8.0f, 21.0f, 6.0f,
	13.0f, 19.0f, 5.0f,
	-17.0f, 22.0f, -23.0f,
	17.0f, 22.0f, -23.0f
};

int main()
{
	// 실행 파일 옆에 복사된 셰이더와 모델을 읽는다.
	wchar_t executablePath[32768];
	const DWORD pathLength = GetModuleFileNameW(nullptr, executablePath, static_cast<DWORD>(std::size(executablePath)));
	if (pathLength == 0 || pathLength == std::size(executablePath))
	{
		std::cerr << "Could not locate the executable directory.\n";
		return EXIT_FAILURE;
	}
	const auto programDirectory = std::filesystem::path(executablePath).parent_path();

	//--- GLFW 초기화 및 OpenGL 버전 설정
	if (glfwInit() != GLFW_TRUE)
	{
		std::cerr << "GLFW initialization failed.\n";
		return EXIT_FAILURE;
	}
	glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
	glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
	glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
	glfwWindowHint(GLFW_SAMPLES, 4);

GLFWwindow* window = glfwCreateWindow(width, height, "TOY BASEBALL", nullptr, nullptr);
	if (window == nullptr)
	{
		std::cerr << "Could not open an OpenGL 3.3 window.\n";
		glfwTerminate();
		return EXIT_FAILURE;
	}
	glfwMakeContextCurrent(window);
	glfwSwapInterval(1);
	glfwSetKeyCallback(window, keyCallback);
	glfwSetMouseButtonCallback(window, mouseButtonCallback);

	//--- GLEW 초기화
	glewExperimental = GL_TRUE;
	const GLenum glewResult = glewInit();
	if (glewResult != GLEW_OK)
	{
		std::cerr << "GLEW initialization failed: " << glewGetErrorString(glewResult) << '\n';
		glfwDestroyWindow(window);
		glfwTerminate();
		return EXIT_FAILURE;
	}

	shaderProgramID = make_shaderProgram(programDirectory);
	const auto modelDirectory = programDirectory / "Assets" / "Models";
	bool resultsLoaded = shaderProgramID != 0;
	for (std::size_t index = 0; resultsLoaded && index < std::size(resultModels); ++index)
	{
		resultsLoaded = InitBuffer(modelDirectory / resultModels[index], scoreboardResults[index]);
	}
	for (std::size_t index = 0; resultsLoaded && index < std::size(occupiedBaseIndicators); ++index)
	{
		const auto filename = "scoreboard_base_" + std::to_string(index + 1) + ".obj";
		resultsLoaded = InitBuffer(modelDirectory / filename, occupiedBaseIndicators[index]);
	}
	for (int row = 0; resultsLoaded && row < 3; ++row)
	{
		for (int index = 0; resultsLoaded && index < lampCounts[row]; ++index)
		{
			const auto filename = std::string("count_") + lampNames[row] + "_" + std::to_string(index + 1) + ".obj";
			resultsLoaded = InitBuffer(modelDirectory / filename, countLamps[lampOffsets[row] + index]);
		}
	}
	for (std::size_t index = 0; resultsLoaded && index < std::size(scoreGlyphs); ++index)
	{
		const auto filename = "score_glyph_" + std::to_string(index) + ".obj";
		resultsLoaded = InitBuffer(modelDirectory / filename, scoreGlyphs[index]);
	}
	if (!resultsLoaded
		|| !InitBuffer(modelDirectory / "stadium.obj", stadium)
		|| !InitBuffer(modelDirectory / "lobby_table.obj", lobbyTable)
		|| !InitBuffer(modelDirectory / "fielder_red.obj", fielder)
		|| !InitBuffer(modelDirectory / "fielder_blue.obj", blueFielder)
		|| !InitBuffer(modelDirectory / "hole.obj", outPocket)
		|| !InitBuffer(modelDirectory / "runner_blue.obj", runner)
		|| !InitBuffer(modelDirectory / "runner_red.obj", redRunner)
		|| !InitBuffer(modelDirectory / "ball.obj", fireworkSpark)
		|| !pitcher.Init(modelDirectory)
		|| !pitchingMachine.Init(modelDirectory)
		|| !batter.Init(modelDirectory)
		|| !ball.Init(modelDirectory)
		|| !InitQuad(uiQuad))
	{
		DeleteBuffer(stadium);
		DeleteBuffer(lobbyTable);
		for (Mesh& result : scoreboardResults) DeleteBuffer(result);
		for (Mesh& indicator : occupiedBaseIndicators) DeleteBuffer(indicator);
		for (Mesh& lamp : countLamps) DeleteBuffer(lamp);
		for (Mesh& glyph : scoreGlyphs) DeleteBuffer(glyph);
		DeleteBuffer(fielder);
		DeleteBuffer(blueFielder);
		DeleteBuffer(runner);
		DeleteBuffer(redRunner);
		DeleteBuffer(fireworkSpark);
		DeleteBuffer(outPocket);
		pitcher.Delete();
		pitchingMachine.Delete();
		batter.Delete();
		ball.Delete();
		if (shaderProgramID != 0) glDeleteProgram(shaderProgramID);
		glfwDestroyWindow(window);
		glfwTerminate();
		return EXIT_FAILURE;
	}

	// 로비에서 PLAY BALL을 누르면 팀 선택 화면으로 이동한다.
	const auto textureDirectory = programDirectory / "Assets" / "Textures";
	Sound::Init(programDirectory / "Assets" / "Sounds");
	teams = LoadTeams(textureDirectory);
	uiTitle = LoadTexture(textureDirectory / "ui_title.png");
	uiHelp = LoadTexture(textureDirectory / "ui_help.png");
	uiLabel1P = LoadTexture(textureDirectory / "ui_label_1p.png");
	uiLabel2P = LoadTexture(textureDirectory / "ui_label_2p.png");
	lobbyTitle = LoadTexture(textureDirectory / "lobby_title.png");
	lobbyPlayLabel = LoadTexture(textureDirectory / "lobby_play_ball.png");
	openingVsLabel = LoadTexture(textureDirectory / "opening_vs.png");
	broadcastCountLabels = LoadTexture(textureDirectory / "broadcast_counts.png");
	teamSelectionAvailable = teams.size() >= 2 && uiTitle != 0 && uiHelp != 0 && uiLabel1P != 0 && uiLabel2P != 0;
	if (teamSelectionAvailable)
	{
		applyTeamUniforms();
	}

	glEnable(GL_DEPTH_TEST);
	glEnable(GL_CULL_FACE);
	glFrontFace(GL_CCW);
	glCullFace(GL_BACK);
	if (!initShadowMap())
	{
		std::cerr << "Could not initialize the stadium shadow map.\n";
	}

	// 빨강(1P)이 먼저 수비하고 파랑(2P)이 먼저 공격한다.
	pitchingMachine.SetKeys(PITCH_KEYS_1P);
	std::cout << "Pitching (1P): A/D = aim left/right, hold and release W = fastball, S = breaking ball\n";

	//--- 메인 루프
	double lastTime = gameTime();
	while (glfwWindowShouldClose(window) == GLFW_FALSE)
	{
		// 프레임 사이 시간. 창을 끌 때처럼 오래 멈췄다 돌아와도 공이 순간이동하지 않게 줄인다.
		const double now = gameTime();
		const float deltaTime = static_cast<float>((std::min)(now - lastTime, 0.05)); // Windows.h의 min 매크로를 피하려고 괄호로 감싼다
		lastTime = now;

		// 예약된 소리를 내고, 투구 중이 아니면 충전 소리를 끈다.
		Sound::Update(now);
		if (pauseMenuOpen || inLobby || choosingTeams || matchFinished) Sound::SetLoop(Sfx::ChargeLoop, false);

		if (pauseMenuOpen)
		{
			if (inLobby) drawLobby(now);
			else if (choosingTeams) drawTeamSelect();
			else if (matchFinished && now >= resultScreenAt) drawGameResult();
			else
			{
				const double celebration = celebrationBase >= 0 ? celebrationDuration : 0.0;
				drawScene(matchFinished ? std::min(now, celebrationStartAt + celebration) : now, pausedStance);
			}
			drawPauseMenu();
			glfwSwapBuffers(window);
			glfwPollEvents();
			continue;
		}

		if (!matchFinished && !inLobby && !choosingTeams) recordRuns(now);
		if (matchFinished)
		{
			const double celebration = celebrationBase >= 0 ? celebrationDuration : 0.0;
			if (now < resultScreenAt)
				drawScene(std::min(now, celebrationStartAt + celebration), 0);
			else
				drawGameResult();
			glfwSwapBuffers(window);
			glfwPollEvents();
			continue;
		}
		if (inLobby)
		{
			drawLobby(now);
			glfwSwapBuffers(window);
			glfwPollEvents();
			continue;
		}
		if (choosingTeams)
		{
			drawTeamSelect();
			glfwSwapBuffers(window);
			glfwPollEvents();
			continue;
		}

		const bool wasInFlight = ball.InFlight();
		if (!runnerMoving(now) && !changingSides(now) && !showingWalkCloseup(now) && !batterEntering(now)
			&& now - lastRunAt >= runScoreDuration)
			pitchingMachine.Update(window, deltaTime, ball);
		// 충전할수록 모터 소리가 높아진다.
		const float chargePower = ball.InFlight() ? -1.0f : pitchingMachine.ChargePower();
		Sound::SetLoop(Sfx::ChargeLoop, chargePower >= 0.0f, 0.55f, 0.8f + 0.9f * chargePower);
		if (!wasInFlight && ball.InFlight()) swungAtPitch = false;
		const bool pitchInFlight = ball.InFlight() && !ball.WasBatted();
		if (!ball.WasBatted()) resultApplied = false;
		// 고속 직구가 한 프레임 사이에 타격 영역을 건너뛰지 않도록 나눠 검사한다.
		const int steps = static_cast<int>(std::ceil(deltaTime * 240.0f));
		const PitchKeys& battingKeys = redBatting ? PITCH_KEYS_1P : PITCH_KEYS_2P;
		const int stance = glfwGetKey(window, battingKeys.right) - glfwGetKey(window, battingKeys.left);
		if (steps > 0)
		{
			const float stepTime = deltaTime / steps;
			for (int step = 1; step <= steps; ++step)
			{
				const double stepEnd = now - (steps - step) * stepTime;
				ball.Update(stepTime);
				batter.CheckContact(stepEnd, stepTime, stance, ball);
				if (ball.IsFieldable()) ball.ResolveFielding(touchesDefense(ball.Position(), stepEnd));
			}
		}
		if (pitchInFlight && !ball.InFlight() && !ball.WasBatted())
		{
			resultShownAt = now;
			Sound::Play(Sfx::Mitt);
			if (swungAtPitch || ball.IsStrikePitch())
			{
				displayedResult = strikeResult;
				if (++countByRow[1] == 3)
				{
					countByRow[0] = countByRow[1] = 0;
					Sound::PlayAt(now + 0.15, Sfx::StrikeOut);
					recordOut(now);
					displayedResult = strikeOutResult;
					resultShownAt = now;
				}
				else Sound::PlayAt(now + 0.15, Sfx::CallStrike);
			}
			else
			{
				displayedResult = ballResult;
				Sound::PlayAt(now + 0.15, Sfx::CallBall);
				if (++countByRow[0] == 4)
				{
					Sound::PlayAt(now + 0.55, Sfx::Walk);
					countByRow[0] = countByRow[1] = 0;
					advanceRunners(1, now, true);
					++battingScore().walks;
					displayedResult = walkResult;
				}
			}
		}
		if (!resultApplied && ball.BasesAwarded() >= 0)
		{
			countByRow[0] = countByRow[1] = 0;
			resultApplied = true;
			displayedResult = ball.BasesAwarded();
			resultShownAt = now;
			switch (ball.BasesAwarded())
			{
			case 0: Sound::PlayAt(now + 0.25, Sfx::Out); break;
			case 4:
				// 홈런: 불꽃놀이
				Sound::PlayAt(now + 0.3, Sfx::Firework);
				Sound::PlayAt(now + 0.9, Sfx::Firework, 0.8f, 1.12f);
				Sound::PlayAt(now + 1.6, Sfx::Firework, 0.7f, 0.9f);
				break;
			}
			if (ball.BasesAwarded() > 0)
			{
				++battingScore().hits;
				advanceRunners(ball.BasesAwarded(), now);
			}
			else recordOut(now);
		}
		const bool showField = (ball.WasBatted() && ball.InFlight()) || runnerMoving(now)
			|| changingSides(now) || showingWalkCloseup(now) || batterEntering(now) || now - lastRunAt < runScoreDisplayDuration;
		const float cameraStep = deltaTime / cameraTransitionTime;
		fieldViewBlend = glm::clamp(fieldViewBlend + (showField ? cameraStep : -cameraStep), 0.0f, 1.0f);
		drawScene(now, stance);
		glfwSwapBuffers(window);
		glfwPollEvents();
	}

	DeleteBuffer(stadium);
	DeleteBuffer(lobbyTable);
	for (Mesh& result : scoreboardResults) DeleteBuffer(result);
	for (Mesh& indicator : occupiedBaseIndicators) DeleteBuffer(indicator);
	for (Mesh& lamp : countLamps) DeleteBuffer(lamp);
	for (Mesh& glyph : scoreGlyphs) DeleteBuffer(glyph);
	DeleteBuffer(fielder);
	DeleteBuffer(blueFielder);
	DeleteBuffer(runner);
	DeleteBuffer(redRunner);
	DeleteBuffer(fireworkSpark);
	DeleteBuffer(outPocket);
	pitcher.Delete();
	pitchingMachine.Delete();
	batter.Delete();
	ball.Delete();
	DeleteBuffer(uiQuad);
	DeleteTeams(teams);
	for (GLuint* texture : {&uiTitle, &uiHelp, &uiLabel1P, &uiLabel2P, &lobbyTitle, &lobbyPlayLabel,
		&openingVsLabel, &broadcastCountLabels})
		if (*texture != 0) glDeleteTextures(1, texture);
	glDeleteFramebuffers(1, &shadowFramebuffer);
	glDeleteTextures(1, &shadowDepthTexture);
	glDeleteProgram(shaderProgramID);
	glfwDestroyWindow(window);
	Sound::Shutdown();
	glfwTerminate();
	return EXIT_SUCCESS;
}

std::string filetobuf(const std::filesystem::path& filePath)
{
	std::ifstream file(filePath);
	if (!file)
	{
		std::wcerr << L"Shader file not found: " << filePath.c_str() << L'\n';
		return {};
	}

	std::ostringstream contents;
	contents << file.rdbuf();
	return contents.str();
}

GLuint make_shader(GLenum type, const std::filesystem::path& filePath)
{
	const std::string source = filetobuf(filePath);
	if (source.empty()) return 0;

	GLuint shader = glCreateShader(type);
	const char* sourceText = source.c_str();
	glShaderSource(shader, 1, &sourceText, nullptr);
	glCompileShader(shader);

	GLint result = GL_FALSE;
	glGetShaderiv(shader, GL_COMPILE_STATUS, &result);
	if (result == GL_FALSE)
	{
		char errorLog[1024]{};
		glGetShaderInfoLog(shader, sizeof(errorLog), nullptr, errorLog);
		std::wcerr << filePath.c_str() << L'\n';
		std::cerr << "Shader compilation failed: " << errorLog << '\n';
		glDeleteShader(shader);
		return 0;
	}
	return shader;
}

GLuint make_shaderProgram(const std::filesystem::path& programDirectory)
{
	const GLuint vertexShader = make_shader(GL_VERTEX_SHADER, programDirectory / "vertex.glsl");
	if (vertexShader == 0) return 0;

	const GLuint fragmentShader = make_shader(GL_FRAGMENT_SHADER, programDirectory / "fragment.glsl");
	if (fragmentShader == 0)
	{
		glDeleteShader(vertexShader);
		return 0;
	}

	const GLuint shaderID = glCreateProgram();
	glAttachShader(shaderID, vertexShader);
	glAttachShader(shaderID, fragmentShader);
	glLinkProgram(shaderID);
	glDeleteShader(vertexShader);
	glDeleteShader(fragmentShader);

	GLint result = GL_FALSE;
	glGetProgramiv(shaderID, GL_LINK_STATUS, &result);
	if (result == GL_FALSE)
	{
		char errorLog[1024]{};
		glGetProgramInfoLog(shaderID, sizeof(errorLog), nullptr, errorLog);
		std::cerr << "Shader linking failed: " << errorLog << '\n';
		glDeleteProgram(shaderID);
		return 0;
	}
	return shaderID;
}

bool initShadowMap()
{
	glGenTextures(1, &shadowDepthTexture);
	glBindTexture(GL_TEXTURE_2D, shadowDepthTexture);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, SHADOW_MAP_SIZE, SHADOW_MAP_SIZE,
		0, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, nullptr);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
	glBindTexture(GL_TEXTURE_2D, 0);

	glGenFramebuffers(1, &shadowFramebuffer);
	glBindFramebuffer(GL_FRAMEBUFFER, shadowFramebuffer);
	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, shadowDepthTexture, 0);
	glDrawBuffer(GL_NONE);
	glReadBuffer(GL_NONE);
	const bool complete = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
	glBindFramebuffer(GL_FRAMEBUFFER, 0);
	if (!complete)
	{
		glDeleteFramebuffers(1, &shadowFramebuffer);
		glDeleteTextures(1, &shadowDepthTexture);
		shadowFramebuffer = 0;
		shadowDepthTexture = 0;
	}
	return complete;
}

void drawShadowCasters(const glm::mat4& viewProjection, double now, int stance)
{
	drawMesh(shaderProgramID, stadium, glm::mat4(1.0f), viewProjection);
	if (celebrationBase != 0) drawFielders(viewProjection, now);
	if (!showingWalkCloseup(now)) pitchingMachine.Draw(shaderProgramID, viewProjection);
	if (celebrationBase >= 0 && now >= celebrationStartAt)
		drawHomeCelebration(viewProjection, now);
	else
	{
		drawBatterLineup(viewProjection, now, stance);
		drawRunners(viewProjection, now);
	}
}

void drawScoreText(std::string_view label, glm::vec3 center, float size, const glm::mat4& viewProjection)
{
	const float advance = 0.79f * size;
	center.x -= (advance * label.size() - 0.15f * size) * 0.5f;
	for (char character : label)
	{
		const auto index = scoreCharacters.find(character);
		if (index != std::string_view::npos)
		{
			glm::vec3 glyphPosition = center;
			const float glyphHeight = character == '-' ? 0.14f * size : size;
			glyphPosition.y += (size - glyphHeight) * 0.5f;
			const glm::mat4 model = glm::scale(glm::translate(glm::mat4(1.0f), glyphPosition),
				glm::vec3(size, glyphHeight, size));
			drawMesh(shaderProgramID, scoreGlyphs[index], model, viewProjection);
		}
		center.x += advance;
	}
}

void drawTeamLogo(int side, glm::vec3 center, float logoHeight, const glm::mat4& viewProjection)
{
	if (teams.size() < 2) return;

	const float logoWidth = logoHeight * teamLogoAspect;
	center -= glm::vec3(logoWidth * 0.5f, logoHeight * 0.5f, 0.0f);
	const glm::mat4 model = glm::scale(glm::translate(glm::mat4(1.0f), center),
		glm::vec3(logoWidth, logoHeight, 1.0f));
	Mesh logo = uiQuad;
	logo.texture = teams[teamChoice[side]].logo;

	const GLint unlitLocation = glGetUniformLocation(shaderProgramID, "unlit");
	glUniform1i(unlitLocation, GL_TRUE);
	glEnable(GL_BLEND);
	glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
	drawMesh(shaderProgramID, logo, model, viewProjection);
	glDisable(GL_BLEND);
	glUniform1i(unlitLocation, GL_FALSE);
}

void drawScoreboard(const glm::mat4& viewProjection)
{
	// 경기장 생성 스크립트의 전광판 앞면 좌표.
	constexpr float boardY = 5.56f;
	constexpr float boardZ = -34.55f;
	constexpr std::string_view headings = "123RHEB";
	for (int column = 0; column < 7; ++column)
	{
		const float x = -4.75f + column * 1.19f;
		drawScoreText(headings.substr(column, 1), {x, boardY + 1.95f, boardZ}, 0.49f, viewProjection);
		for (int row = 0; row < 2; ++row)
		{
			const TeamScore& score = teamScores[1 - row];
			const int values[] = {score.inningRuns[0], score.inningRuns[1], score.inningRuns[2],
				score.runs, score.hits, score.errors, score.walks};
			const float y = boardY + 1.25f - row * 0.63f;
			drawScoreText(std::to_string(values[column]), {x, y, boardZ}, 0.47f, viewProjection);
		}
	}
	for (int row = 0; row < 2; ++row)
	{
		const float centerY = boardY + 1.505f - row * 0.675f;
		drawTeamLogo(1 - row, {-5.73f, centerY, boardZ}, 0.56f, viewProjection);
	}
}

float resultScreenScale()
{
	return std::min(width / 960.0f, height / 560.0f);
}

constexpr glm::vec4 resultMenuButton(-74.0f, 6.0f, 148.0f, 32.0f);

glm::vec4 resultMenuBounds()
{
	const float scale = resultScreenScale();
	return {width * 0.5f + resultMenuButton.x * scale,
		height * 0.5f + (resultMenuButton.y - 280.0f) * scale,
		resultMenuButton.z * scale, resultMenuButton.w * scale};
}

void drawGameResult()
{
	glfwGetFramebufferSize(glfwGetCurrentContext(), &width, &height);
	if (width <= 0 || height <= 0) return;

	glViewport(0, 0, width, height);
	glClearColor(0.07f, 0.10f, 0.15f, 1.0f);
	glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
	glUseProgram(shaderProgramID);
	glDisable(GL_DEPTH_TEST);
	glUniform1i(glGetUniformLocation(shaderProgramID, "depthPass"), GL_FALSE);
	glUniform1i(glGetUniformLocation(shaderProgramID, "solidTriangle"), GL_FALSE);
	glUniform1i(glGetUniformLocation(shaderProgramID, "useShadowMap"), GL_FALSE);
	glUniform1i(glGetUniformLocation(shaderProgramID, "receiveBallShadow"), GL_FALSE);
	const GLint colorLocation = glGetUniformLocation(shaderProgramID, "sparkColor");
	const GLint unlitLocation = glGetUniformLocation(shaderProgramID, "unlit");

	const float scale = resultScreenScale();
	const float halfWidth = width * 0.5f / scale;
	const float halfHeight = height * 0.5f / scale;
	const auto screen = glm::ortho(-halfWidth, halfWidth, 280.0f - halfHeight,
		280.0f + halfHeight, -10.0f, 10.0f);
	const auto rect = [&](float x, float y, float w, float h, const glm::vec3& color)
	{
		glUniform3fv(colorLocation, 1, glm::value_ptr(color));
		const auto model = glm::scale(glm::translate(glm::mat4(1.0f), glm::vec3(x, y, 0)),
			glm::vec3(w, h, 1));
		drawMesh(shaderProgramID, uiQuad, model, screen);
	};
	const auto logo = [&](int side, float x, float y, float size)
	{
		glUniform3f(colorLocation, 0, 0, 0);
		drawTeamLogo(side, {x, y, 0}, size, screen);
	};
	const auto pixelLabel = [&](const std::string_view* label, float centerX, float centerY,
		float pixel, const glm::vec3& color)
	{
		const float labelX = centerX - label[0].size() * pixel * 0.5f;
		for (int row = 0; row < 5; ++row)
			for (size_t col = 0; col < label[row].size(); ++col)
				if (label[row][col] == '#')
					rect(labelX + col * pixel, centerY + (1.5f - row) * pixel, pixel, pixel, color);
	};

	// 상태 표시는 전광판 숫자와 같은 픽셀 모양으로 그린다.
	constexpr std::string_view win[] = {"#...# ### #...#", "#...# .#. ##..#", "#.#.# .#. #.#.#",
		"#.#.# .#. #..##", ".#.#. ### #...#"};
	constexpr std::string_view lose[] = {"#.. .#. .## ###", "#.. #.# #.. #..", "#.. #.# .#. ##.",
		"#.. #.# ..# #..", "### .#. ##. ###"};
	constexpr std::string_view draw[] = {"##. ##. .#. #...#", "#.# #.# #.# #...#", "#.# ##. ### #.#.#",
		"#.# #.# #.# #.#.#", "##. #.# #.# .#.#."};
	const bool tied = teamScores[0].runs == teamScores[1].runs;
	for (int row = 0; row < 2; ++row)
	{
		const int side = 1 - row;
		const float x = -432.0f + row * 444.0f;
		const bool won = teamScores[side].runs > teamScores[1 - side].runs;
		const glm::vec3 status = tied ? glm::vec3(0.84f, 0.87f, 0.92f)
			: won ? glm::vec3(0.46f, 0.88f, 0.63f) : glm::vec3(1.0f, 0.59f, 0.57f);
		rect(x, 316, 420, 200, {0.12f, 0.17f, 0.24f});
		rect(x, 316, 420, 4, status);
		logo(side, x + 115, 418, 168);
		pixelLabel(tied ? draw : won ? win : lose, x + 298.0f, 422.5f, 9.0f, status);
	}

	rect(-432, 44, 864, 244, {0.12f, 0.17f, 0.24f});
	rect(-432, 226, 864, 62, {0.17f, 0.23f, 0.31f});
	rect(-432, 48, 864, 86, {0.10f, 0.14f, 0.20f});
	rect(-5, 48, 104, 240, {0.21f, 0.29f, 0.37f});
	rect(-432, 134, 864, 2, {0.24f, 0.31f, 0.40f});
	logo(1, -367, 181, 70);
	logo(0, -367, 91, 70);

	glUniform1i(unlitLocation, GL_TRUE);
	constexpr std::string_view headings = "123RHEB";
	for (int column = 0; column < 7; ++column)
	{
		const float x = -265.0f + 104.0f * column;
		glUniform3f(colorLocation, 0.77f, 0.83f, 0.90f);
		drawScoreText(headings.substr(column, 1), {x, 245, 0}, 24, screen);
		for (int row = 0; row < 2; ++row)
		{
			const TeamScore& score = teamScores[1 - row];
			const int values[] = {score.inningRuns[0], score.inningRuns[1], score.inningRuns[2],
				score.runs, score.hits, score.errors, score.walks};
			const std::string value = std::to_string(values[column]);
			const float size = std::min(34.0f, 88.0f / (0.79f * value.size()));
			glUniform3f(colorLocation, 0.96f, 0.97f, 1.0f);
			drawScoreText(value, {x, 181.0f - row * 90.0f - size * 0.5f, 0}, size, screen);
		}
	}
	const bool hovered = cursorOnPlayButton(glfwGetCurrentContext(), resultMenuBounds());
	rect(resultMenuButton.x, resultMenuButton.y, resultMenuButton.z, resultMenuButton.w,
		hovered ? glm::vec3(0.27f, 0.37f, 0.49f) : glm::vec3(0.19f, 0.27f, 0.37f));
	constexpr std::string_view menu[] = {"#...# ### #...# #.#", "##.## #.. ##..# #.#",
		"#.#.# ##. #.#.# #.#", "#...# #.. #..## #.#", "#...# ### #...# ###"};
	pixelLabel(menu, 0, resultMenuButton.y + resultMenuButton.w * 0.5f, 3.0f, {0.96f, 0.97f, 1.0f});
	glUniform3f(colorLocation, 0, 0, 0);
	glUniform1i(unlitLocation, GL_FALSE);
	glEnable(GL_DEPTH_TEST);
	glBindVertexArray(0);
}

void drawBroadcastScore(const bool (&occupiedBases)[3], bool showInningChange)
{
	const float screenWidth = static_cast<float>(width), screenHeight = static_cast<float>(height);
	const float scale = std::min({1.35f, screenWidth / 900.0f, screenHeight / 520.0f});
	const glm::mat4 screen = glm::ortho(0.0f, screenWidth / scale, 0.0f, screenHeight / scale);
	const float left = 16.0f, bottom = screenHeight / scale - 116.0f;
	const GLint colorLocation = glGetUniformLocation(shaderProgramID, "sparkColor");
	const GLint unlitLocation = glGetUniformLocation(shaderProgramID, "unlit");
	const glm::vec3 cream(1.0f, 0.92f, 0.77f), navy(0.06f, 0.10f, 0.17f);
	const glm::vec3 inactive(0.27f, 0.34f, 0.43f), gold(1.0f, 0.72f, 0.23f);

	glDisable(GL_DEPTH_TEST);
	const auto block = [&](float x, float y, float w, float h, const glm::vec3& color, float angle = 0.0f)
	{
		glm::mat4 model = glm::translate(glm::mat4(1.0f), {x, y, 0.0f});
		model = glm::rotate(model, glm::radians(angle), {0.0f, 0.0f, 1.0f});
		model = glm::scale(model, {w, h, 1.0f});
		model = glm::translate(model, {-0.5f, -0.5f, 0.0f});
		glUniform3fv(colorLocation, 1, glm::value_ptr(color));
		drawMesh(shaderProgramID, uiQuad, model, screen);
	};
	const auto number = [&](const std::string& value, float x, float y, float size)
	{
		glUniform3fv(colorLocation, 1, glm::value_ptr(cream));
		drawScoreText(value, {x, y - size * 0.5f, 0.0f}, size, screen);
	};
	const auto inning = [&](float x, float y, float size)
	{
		const GLint triangleLocation = glGetUniformLocation(shaderProgramID, "solidTriangle");
		glUniform1i(triangleLocation, GL_TRUE);
		block(x, y, size * 0.66f, size * 0.53f, gold, halfInning % 2 == 0 ? 0.0f : 180.0f);
		glUniform1i(triangleLocation, GL_FALSE);
		number(std::to_string(halfInning / 2 + 1), x + size * 0.73f, y, size);
	};

	if (showInningChange)
	{
		const float x = screenWidth / scale * 0.5f, y = screenHeight / scale * 0.66f;
		const float bannerWidth = matchFinished ? 160.0f : 100.0f;
		block(x, y, bannerWidth, 42, navy);
		block(x, y + 20, bannerWidth, 2, gold);
		if (matchFinished)
		{
			constexpr std::string_view gameOver[] = {
				".##. .##. #...# ####    .##. #...# #### ###.",
				"#... #..# ##.## #...    #..# #...# #... #..#",
				"#.## #### #.#.# ###.    #..# #...# ###. ###.",
				"#..# #..# #...# #...    #..# .#.#. #... #.#.",
				".##. #..# #...# ####    .##. ..#.. #### #..#"
			};
			constexpr float pixel = 3.0f;
			const float leftEdge = x - (gameOver[0].size() - 1) * pixel * 0.5f;
			for (int row = 0; row < 5; ++row)
				for (size_t col = 0; col < gameOver[row].size(); ++col)
					if (gameOver[row][col] == '#')
						block(leftEdge + col * pixel, y + (2 - row) * pixel, pixel, pixel, cream);
		}
		else
			inning(x - 10, y, 24);
		glUniform3f(colorLocation, 0.0f, 0.0f, 0.0f);
		glEnable(GL_DEPTH_TEST);
		return;
	}

	block(left + 121, bottom + 51, 246, 102, {0.025f, 0.045f, 0.08f});
	block(left + 70, bottom + 82, 136, 34, {0.10f, 0.16f, 0.25f});
	block(left + 70, bottom + 46, 136, 34, navy);
	block(left + 112, bottom + 64, 52, 70, {0.15f, 0.22f, 0.32f});
	block(left + 191, bottom + 64, 102, 70, navy);
	block(left + 121, bottom + 13, 238, 22, {0.12f, 0.18f, 0.27f});
	block(left + 121, bottom + 101, 246, 2, gold);
	number(std::to_string(teamScores[1].runs), left + 112, bottom + 82, 20);
	number(std::to_string(teamScores[0].runs), left + 112, bottom + 46, 20);
	for (int base = 0; base < 3; ++base)
	{
		const float x = left + 191 + (1 - base) * 18.0f;
		const float y = bottom + (base == 1 ? 87.0f : 69.0f);
		block(x, y, 14, 14, inactive, 45.0f);
		block(x, y, 10, 10, occupiedBases[base] ? gold : navy, 45.0f);
	}
	inning(left + 184, bottom + 42, 16);
	const glm::vec3 countColors[] = {{0.38f, 0.90f, 0.58f}, gold, {1.0f, 0.36f, 0.34f}};
	for (int row = 0; row < 3; ++row)
		for (int index = 0; index < lampCounts[row]; ++index)
			block(left + 36 + row * 76 + index * 13, bottom + 13, 8, 8,
				index < countByRow[row] ? countColors[row] : inactive, 45.0f);

	glUniform3f(colorLocation, 0.0f, 0.0f, 0.0f);
	drawTeamLogo(1, {left + 33, bottom + 82, 0.0f}, 33, screen);
	drawTeamLogo(0, {left + 33, bottom + 46, 0.0f}, 33, screen);
	if (broadcastCountLabels != 0)
	{
		Mesh labels = uiQuad;
		labels.texture = broadcastCountLabels;
		const glm::mat4 model = glm::scale(glm::translate(glm::mat4(1.0f), {left, bottom + 2, 0.0f}),
			glm::vec3(228, 22, 1));
		glEnable(GL_BLEND);
		glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
		glUniform1i(unlitLocation, GL_TRUE);
		drawMesh(shaderProgramID, labels, model, screen);
		glUniform1i(unlitLocation, GL_FALSE);
		glDisable(GL_BLEND);
	}
	glEnable(GL_DEPTH_TEST);
}

GLvoid drawScene(double now, int stance)
{
	GLFWwindow* window = glfwGetCurrentContext();
	glfwGetFramebufferSize(window, &width, &height);
	if (width == 0 || height == 0) return;
	glUseProgram(shaderProgramID);

	// 주 조명에서 보이는 가장 가까운 표면의 깊이를 먼저 기록한다.
	const glm::mat4 lightView = glm::lookAt(glm::make_vec3(lightPositions),
		glm::vec3(0.0f, 0.0f, -12.0f), glm::vec3(0.0f, 1.0f, 0.0f));
	const glm::mat4 lightProjection = glm::perspective(glm::radians(110.0f), 1.0f, 2.0f, 90.0f);
	const glm::mat4 lightViewProjection = lightProjection * lightView;
	const GLint depthPass = glGetUniformLocation(shaderProgramID, "depthPass");
	if (shadowFramebuffer != 0)
	{
		glBindFramebuffer(GL_FRAMEBUFFER, shadowFramebuffer);
		glViewport(0, 0, SHADOW_MAP_SIZE, SHADOW_MAP_SIZE);
		glClear(GL_DEPTH_BUFFER_BIT);
		glUniform1i(depthPass, GL_TRUE);
		glEnable(GL_POLYGON_OFFSET_FILL);
		glPolygonOffset(1.5f, 2.0f);
		drawShadowCasters(lightViewProjection, now, stance);
		glDisable(GL_POLYGON_OFFSET_FILL);
		glUniform1i(depthPass, GL_FALSE);
		glBindFramebuffer(GL_FRAMEBUFFER, 0);
	}

	glViewport(0, 0, width, height);
	glClearColor(0.10f, 0.13f, 0.18f, 1.0f);
	glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

	// 홈플레이트 바로 뒤 낮은 곳에서 2루 쪽을 내려다본다.
	// 타자와 홈이 화면 아래에 크게, 1·3루가 화면 가운데쯤, 외야 펜스가 화면 위 끝에 온다.
	const bool celebrating = celebrationBase >= 0;
	const float celebrationCameraStep = celebrating ? static_cast<float>(now - matchFinishedAt) / cameraTransitionTime : 0.0f;
	const float cameraBlend = glm::smoothstep(0.0f, 1.0f, fieldViewBlend + celebrationCameraStep);
	glm::vec3 eye = glm::mix(glm::vec3(0, 1.5f, 2), glm::vec3(0, 8.75f, 8.25f), cameraBlend);
	glm::vec3 target = glm::mix(glm::vec3(0, 0, -5), glm::vec3(0, 0, -13.5f), cameraBlend);
	const float runElapsed = static_cast<float>(now - runnerStart);
	const bool homeRun = !celebrating && displayedResult == 4 && runnerMoving(now);
	const bool walkCloseup = !celebrating && showingWalkCloseup(now);
	float nearPlane = 1.0f;
	float zoom = 0.0f;
	if (walkCloseup)
	{
		const float returnStart = walkZoomInTime + walkFaceHoldTime;
		const float closeup = glm::smoothstep(0.0f, walkZoomInTime, runElapsed)
			* (1.0f - glm::smoothstep(returnStart, returnStart + walkZoomOutTime, runElapsed));
		const glm::vec3 face = pitcher.Position() + glm::vec3(0, 1.78f * PLAYER_SCALE, 0);
		eye = glm::mix(eye, face + glm::vec3(0.29f, 0.14f, 1.2f), closeup);
		target = glm::mix(target, face, closeup);
		nearPlane = glm::mix(nearPlane, 0.06f, closeup);
		zoom = closeup;
	}
	else if (homeRun)
	{
		const float duration = static_cast<float>(4 * secondsPerBase);
		const float orbitBlend = glm::smoothstep(0.0f, 0.55f, runElapsed)
			* (1.0f - glm::smoothstep(duration - 0.55f, duration, runElapsed));
		const float angle = glm::two_pi<float>() * glm::smoothstep(0.4f, duration - 0.4f, runElapsed);
		const glm::vec3 center(0, 2.5f, -13.5f);
		const glm::vec3 orbitEye = center + glm::vec3(33.0f * std::sin(angle), 21.0f, 33.0f * std::cos(angle));
		eye = glm::mix(eye, orbitEye, orbitBlend);
		target = glm::mix(target, center, orbitBlend);
	}
	const glm::mat4 view = glm::lookAt(eye, target, glm::vec3(0, 1, 0));
	const float aspect = static_cast<float>(width) / static_cast<float>(height);
	// 홈플레이트 앞에 모인 선수도 타격 후 구도 안에 들어오게 세로 화각을 넓힌다.
	const float fieldFov = celebrationBase == 4 ? glm::mix(54.0f, 66.0f, cameraBlend) : 54.0f;
	const float baseFov = glm::radians(glm::mix(fieldFov, 17.0f, zoom));
	// 기본 창(3:2)보다 좁아지면 세로 시야를 넓혀 1·3루가 화면 밖으로 나가지 않게 한다.
	const float minAspect = 1.5f;
	const float fov = aspect < minAspect ? 2.0f * std::atan(std::tan(baseFov / 2) * minAspect / aspect) : baseFov;
	const glm::mat4 projection = glm::perspective(fov, aspect, nearPlane, 200.0f);
	const glm::mat4 viewProjection = projection * view;

	glActiveTexture(GL_TEXTURE0);
	glBindTexture(GL_TEXTURE_2D, shadowDepthTexture);
	glUniform1i(glGetUniformLocation(shaderProgramID, "shadowMap"), 0);
	glUniform1i(glGetUniformLocation(shaderProgramID, "useShadowMap"), shadowFramebuffer != 0);
	glUniformMatrix4fv(glGetUniformLocation(shaderProgramID, "lightViewProjection"), 1, GL_FALSE,
		glm::value_ptr(lightViewProjection));
	glUniform3fv(glGetUniformLocation(shaderProgramID, "lightPositions[0]"), 4, lightPositions);
	const GLint shadowLocation = glGetUniformLocation(shaderProgramID, "receiveBallShadow");
	glUniform1i(shadowLocation, ball.InFlight());
	if (ball.InFlight())
	{
		glUniform3fv(glGetUniformLocation(shaderProgramID, "ballPosition"), 1, glm::value_ptr(ball.Position()));
		glUniform1f(glGetUniformLocation(shaderProgramID, "ballRadius"), Ball::Radius());
	}
	drawMesh(shaderProgramID, stadium, glm::mat4(1.0f), viewProjection);
	glUniform1i(shadowLocation, GL_FALSE);
	drawScoreboard(viewProjection);
	for (int row = 0; row < 3; ++row)
	{
		for (int index = 0; index < countByRow[row]; ++index)
			drawMesh(shaderProgramID, countLamps[lampOffsets[row] + index], glm::mat4(1.0f), viewProjection);
	}
	// 볼·스트라이크와 아웃은 주루가 없으므로 잠깐 표시한다.
	if (((displayedResult == 0 || displayedResult == strikeOutResult) && now - resultShownAt < 1.25)
		|| ((displayedResult == ballResult || displayedResult == strikeResult)
			&& now - resultShownAt < pitchCallDisplayDuration)
		|| (displayedResult > 0 && displayedResult <= walkResult && runnerMoving(now)))
	{
		drawMesh(shaderProgramID, scoreboardResults[displayedResult], glm::mat4(1.0f), viewProjection);
	}
	bool occupiedBases[3]{};
	for (const BaseRunner& baseRunner : baseRunners)
	{
		const int reachedBase = std::min(baseRunner.destination,
			baseRunner.startBase + static_cast<int>((now - runnerStart) / secondsPerBase));
		if (reachedBase >= 1 && reachedBase <= 3) occupiedBases[reachedBase - 1] = true;
	}
	for (std::size_t index = 0; index < std::size(occupiedBases); ++index)
	{
		if (occupiedBases[index])
		{
			drawMesh(shaderProgramID, occupiedBaseIndicators[index],
				glm::mat4(1.0f), viewProjection);
		}
	}
	if (celebrationBase != 0) drawFielders(viewProjection, now);
	if (!walkCloseup) pitchingMachine.Draw(shaderProgramID, viewProjection);
	if (celebrating && now >= celebrationStartAt)
		drawHomeCelebration(viewProjection, now);
	else
	{
		drawBatterLineup(viewProjection, now, stance);
		drawRunners(viewProjection, now);
	}
	ball.Draw(shaderProgramID, viewProjection);
	ball.DrawTrail(shaderProgramID, viewProjection);
	if (walkCloseup) drawSurprisedPitcher(viewProjection);
	if (homeRun) drawHomeRunFireworks(viewProjection, runElapsed);
	if (!matchFinished && now < openingUntil && lobbyPlayLabel != 0)
	{
		const float bannerWidth = std::min({width * 0.78f, height * 1.7f, 760.0f});
		const float bannerHeight = bannerWidth * 0.24f;
		const glm::mat4 screen = glm::ortho(0.0f, static_cast<float>(width), 0.0f, static_cast<float>(height));
		const glm::mat4 model = glm::scale(glm::translate(glm::mat4(1.0f),
			glm::vec3((width - bannerWidth) * 0.5f, height * 0.92f - bannerHeight * 0.5f, 0.0f)),
			glm::vec3(bannerWidth, bannerHeight, 1.0f));
		Mesh banner = uiQuad;
		banner.texture = lobbyPlayLabel;
		const GLint unlitLocation = glGetUniformLocation(shaderProgramID, "unlit");
		glDisable(GL_DEPTH_TEST);
		glEnable(GL_BLEND);
		glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
		glUniform1i(unlitLocation, GL_TRUE);
		drawMesh(shaderProgramID, banner, model, screen);
		const float logoHeight = std::min({bannerWidth * 0.68f, height * 0.68f, width * 0.43f});
		const float matchupY = height * 0.5f;
		const float centerX = width * 0.5f;
		if (openingVsLabel != 0)
		{
			const float vsSize = logoHeight * 0.62f;
			banner.texture = openingVsLabel;
			const glm::mat4 vsModel = glm::scale(glm::translate(glm::mat4(1.0f),
				glm::vec3(centerX - vsSize * 0.5f, matchupY - vsSize * 0.5f, 0.0f)),
				glm::vec3(vsSize, vsSize, 1.0f));
			drawMesh(shaderProgramID, banner, vsModel, screen);
		}
		glUniform1i(unlitLocation, GL_FALSE);
		glDisable(GL_BLEND);
		drawTeamLogo(0, {centerX - logoHeight * 0.74f, matchupY, 0.0f}, logoHeight, screen);
		drawTeamLogo(1, {centerX + logoHeight * 0.74f, matchupY, 0.0f}, logoHeight, screen);
		glEnable(GL_DEPTH_TEST);
	}
	const bool showGameOver = matchFinished && (!celebrating || now >= celebrationStartAt + celebrationDuration);
	if (showGameOver || (!matchFinished && fieldViewBlend > 0.0f && now - scoreShownAt < scoreDisplayDuration))
	{
		const glm::mat4 hudProjection = glm::ortho(-aspect, aspect, -1.0f, 1.0f);
		const std::string score = std::to_string(teamScores[1].runs) + " - "
			+ std::to_string(teamScores[0].runs);
		constexpr float logoHeightScale = 1.35f;
		constexpr float logoGapScale = 0.30f;
		const float scoreWidthScale = 0.79f * score.size() - 0.15f;
		constexpr float logoWidthScale = logoHeightScale * teamLogoAspect;
		const float size = std::min(0.34f, 1.8f * aspect /
			(scoreWidthScale + 2.0f * (logoGapScale + logoWidthScale)));
		const float logoX = (scoreWidthScale * 0.5f + logoGapScale + logoWidthScale * 0.5f) * size;
		glDisable(GL_DEPTH_TEST);
		drawScoreText(score, {0.0f, -size * 0.5f, 0.0f}, size, hudProjection);
		drawTeamLogo(1, {-logoX, 0.0f, 0.0f}, logoHeightScale * size, hudProjection);
		drawTeamLogo(0, {logoX, 0.0f, 0.0f}, logoHeightScale * size, hudProjection);
		glEnable(GL_DEPTH_TEST);
		if (showGameOver || changingSides(now))
			drawBroadcastScore(occupiedBases, true);
	}

	if (!matchFinished && now >= openingUntil && !changingSides(now))
		drawBroadcastScore(occupiedBases, false);
	glBindTexture(GL_TEXTURE_2D, 0);
	glBindVertexArray(0);
}

void openTeamSelect()
{
	inLobby = false;
	choosingTeams = teamSelectionAvailable;
	Sound::Play(Sfx::UiConfirm);
	if (choosingTeams)
		std::cout << "Choose teams: 1P A/D, 2P Left/Right, Enter to start, 1-3 to choose an inning\n"
			<< "Debug starts: 4 = top 3rd, two outs, home leads 1-0; 5 = bottom 3rd, tied, bases loaded\n";
}

void startMatch(int menuNumber = 1)
{
	if (teamChoice[0] == teamChoice[1])
	{
		Sound::Play(Sfx::UiDeny);
		return;
	}
	applyTeamUniforms();
	const int startingInning = std::min(menuNumber, matchInnings);
	halfInning = (startingInning - 1) * 2;
	inLobby = false;
	choosingTeams = false;
	const double now = gameTime();
	Sound::ClearScheduled();
	Sound::Play(Sfx::UiConfirm);
	Sound::PlayAt(now + 0.15, Sfx::Opening);
	if (menuNumber == 4)
	{
		countByRow[2] = 2;
		teamScores[0].inningRuns[0] = 1;
		teamScores[0].runs = 1;
	}
	else if (menuNumber == 5)
	{
		++halfInning;
		redBatting = true;
		pitchingMachine.SetKeys(PITCH_KEYS_2P);
		baseRunners = {{1, 1}, {2, 2}, {3, 3}};
		runnerStart = now - 4 * secondsPerBase;
		glfwSetWindowTitle(glfwGetCurrentContext(), "TOY BASEBALL - Red batting");
	}
	else
	{
		// 교대 연출 중 새 선수들이 나오는 구간만 개막에 사용한다.
		changeStart = now - changeLeadIn - changeRunTime;
		openingUntil = changeStart + changeDuration;
		patrolPause += changeRunTime;
		fieldViewBlend = 1.0f;
	}
	if (teams.size() >= 2)
		std::cout << "1P: " << teams[teamChoice[0]].name << " (home), 2P: "
			<< teams[teamChoice[1]].name << " (away)" << std::endl;
}

glm::vec4 teamPlayRect(float screenWidth, float screenHeight)
{
	const float buttonWidth = std::min({screenWidth * 0.44f, screenHeight * 0.27f, 220.0f});
	return {(screenWidth - buttonWidth) * 0.5f, screenHeight * 0.055f, buttonWidth, buttonWidth * 0.24f};
}

// 왼쪽 아래를 원점으로 하는 로비 버튼의 화면 좌표.
glm::vec4 lobbyPlayRect(float screenWidth, float screenHeight)
{
	const float buttonWidth = std::min({screenWidth * 0.45f, screenHeight * 0.43f, 288.0f});
	return {(screenWidth - buttonWidth) * 0.5f, screenHeight * 0.235f, buttonWidth, buttonWidth * 0.24f};
}

bool cursorOnPlayButton(GLFWwindow* window, const glm::vec4& button)
{
	int windowWidth, windowHeight;
	glfwGetWindowSize(window, &windowWidth, &windowHeight);
	if (windowWidth <= 0 || windowHeight <= 0) return false;
	double cursorX, cursorY;
	glfwGetCursorPos(window, &cursorX, &cursorY);
	const double x = cursorX * width / windowWidth;
	const double y = (windowHeight - cursorY) * height / windowHeight;
	return x >= button.x && x <= button.x + button.z && y >= button.y && y <= button.y + button.w;
}

void returnToLobby(GLFWwindow* window)
{
	closePauseMenu();
	Sound::ClearScheduled();
	Sound::StopLoops();
	inLobby = true;
	choosingTeams = false;
	matchFinished = false;
	celebrationBase = -1;
	halfInning = 0;
	for (TeamScore& score : teamScores) score = {};
	for (int& count : countByRow) count = 0;
	redBatting = false;
	swungAtPitch = false;
	resultApplied = false;
	displayedResult = -1;
	baseRunners.clear();
	retiringRunners.clear();
	changeStart = -changeDuration;
	openingUntil = 0.0;
	batterEntranceAt = -batterEntranceDuration;
	scoreShownAt = lastRunAt = -10.0;
	patrolPause = 0.0;
	fieldViewBlend = 0.0f;
	batter.ResetSwing();
	pitchingMachine.Reset();
	ball.Reset();
	glfwSetWindowTitle(window, "TOY BASEBALL");
}

glm::vec4 pauseMenuBounds(int item)
{
	const float scale = std::min(width / 960.0f, height / 640.0f);
	return {width * 0.5f - 180.0f * scale,
		height * 0.5f + (45.0f - 72.0f * item) * scale, 360.0f * scale, 56.0f * scale};
}

void activatePauseMenu(GLFWwindow* window, int item)
{
	Sound::Play(Sfx::UiConfirm);
	if (item == 0) closePauseMenu();
	else if (item == 1) returnToLobby(window);
	else if (item == 2) glfwSetWindowShouldClose(window, GLFW_TRUE);
}

void drawPauseMenu()
{
	glfwGetFramebufferSize(glfwGetCurrentContext(), &width, &height);
	if (width <= 0 || height <= 0) return;
	glViewport(0, 0, width, height);
	glUseProgram(shaderProgramID);
	glDisable(GL_DEPTH_TEST);
	glDisable(GL_CULL_FACE);
	glDisable(GL_BLEND);
	for (const char* name : {"depthPass", "solidTriangle", "useShadowMap", "receiveBallShadow"})
		glUniform1i(glGetUniformLocation(shaderProgramID, name), GL_FALSE);
	const GLint colorLocation = glGetUniformLocation(shaderProgramID, "sparkColor");
	const glm::mat4 screen = glm::ortho(0.0f, static_cast<float>(width), 0.0f, static_cast<float>(height));
	const float scale = std::min(width / 960.0f, height / 640.0f);
	const auto rect = [&](const glm::vec4& bounds, const glm::vec3& color)
	{
		glUniform3fv(colorLocation, 1, glm::value_ptr(color));
		const auto model = glm::scale(glm::translate(glm::mat4(1.0f), glm::vec3(bounds.x, bounds.y, 0)),
			glm::vec3(bounds.z, bounds.w, 1));
		drawMesh(shaderProgramID, uiQuad, model, screen);
	};
	const auto text = [&](std::string_view label, float centerY, float pixel, const glm::vec3& color)
	{
		// 5x7 픽셀 글자. M/N처럼 비슷한 글자도 구분할 수 있게 폭을 확보한다.
		constexpr unsigned char alphabet[][7] = {
			{14,17,17,31,17,17,17}, {30,17,17,30,17,17,30}, {14,17,16,16,16,17,14},
			{30,17,17,17,17,17,30}, {31,16,16,30,16,16,31}, {31,16,16,30,16,16,16},
			{14,17,16,23,17,17,15}, {17,17,17,31,17,17,17}, {14,4,4,4,4,4,14},
			{7,2,2,2,2,18,12}, {17,18,20,24,20,18,17}, {16,16,16,16,16,16,31},
			{17,27,21,21,17,17,17}, {17,25,25,21,19,19,17}, {14,17,17,17,17,17,14},
			{30,17,17,30,16,16,16}, {14,17,17,17,21,18,13}, {30,17,17,30,20,18,17},
			{15,16,16,14,1,1,30}, {31,4,4,4,4,4,4}, {17,17,17,17,17,17,14},
			{17,17,17,17,17,10,4}, {17,17,17,21,21,21,10}, {17,17,10,4,10,17,17},
			{17,17,10,4,4,4,4}, {31,1,2,4,8,16,31}
		};
		pixel *= scale;
		const float left = width * 0.5f - (label.size() * 6.0f - 1.0f) * pixel * 0.5f;
		for (size_t letter = 0; letter < label.size(); ++letter)
		{
			const char c = label[letter];
			if (c < 'A' || c > 'Z') continue;
			for (int row = 0; row < 7; ++row)
				for (int col = 0; col < 5; ++col)
					if (alphabet[c - 'A'][row] & (1 << (4 - col)))
						rect({left + (letter * 6 + col) * pixel,
							centerY + (2.5f - row) * pixel, pixel, pixel}, color);
		}
	};
	const float centerY = height * 0.5f;
	rect({width * 0.5f - 224 * scale, centerY - 204 * scale, 448 * scale, 408 * scale}, {0.30f, 0.40f, 0.53f});
	rect({width * 0.5f - 220 * scale, centerY - 200 * scale, 440 * scale, 400 * scale}, {0.07f, 0.10f, 0.16f});
	text(!inLobby && !choosingTeams && !matchFinished ? "PAUSED" : "MENU", centerY + 146 * scale,
		6.0f, {0.96f, 0.97f, 1.0f});
	constexpr std::string_view labels[] = {"RESUME", "MAIN MENU", "QUIT"};
	for (int item = 0; item < 3; ++item)
	{
		const glm::vec4 bounds = pauseMenuBounds(item);
		const bool selected = pauseMenuSelection == item || cursorOnPlayButton(glfwGetCurrentContext(), bounds);
		rect(bounds, selected ? glm::vec3(0.24f, 0.42f, 0.64f) : glm::vec3(0.14f, 0.20f, 0.29f));
		text(labels[item], bounds.y + bounds.w * 0.5f, 4.0f, {0.96f, 0.97f, 1.0f});
	}
	text("ESC BACK   ENTER SELECT", centerY - 164 * scale, 2.2f, {0.67f, 0.76f, 0.88f});
	glUniform3f(colorLocation, 0, 0, 0);
	glEnable(GL_DEPTH_TEST);
	glEnable(GL_CULL_FACE);
	glBindVertexArray(0);
}

void mouseButtonCallback(GLFWwindow* window, int button, int action, int)
{
	if (button != GLFW_MOUSE_BUTTON_LEFT || action != GLFW_PRESS) return;
	if (pauseMenuOpen)
	{
		glfwGetFramebufferSize(window, &width, &height);
		if (width <= 0 || height <= 0) return;
		for (int item = 0; item < 3; ++item)
			if (cursorOnPlayButton(window, pauseMenuBounds(item)))
			{
				activatePauseMenu(window, item);
				break;
			}
		return;
	}
	if (!matchFinished && !inLobby && !choosingTeams) return;
	glfwGetFramebufferSize(window, &width, &height);
	if (width <= 0 || height <= 0) return;
	if (matchFinished)
	{
		if (gameTime() >= resultScreenAt && cursorOnPlayButton(window, resultMenuBounds()))
		{
			Sound::Play(Sfx::UiConfirm);
			returnToLobby(window);
		}
		return;
	}
	const float screenWidth = static_cast<float>(width), screenHeight = static_cast<float>(height);
	const glm::vec4 bounds = inLobby ? lobbyPlayRect(screenWidth, screenHeight) : teamPlayRect(screenWidth, screenHeight);
	if (!cursorOnPlayButton(window, bounds)) return;
	if (inLobby) openTeamSelect();
	else startMatch();
}

void drawLobbyGame(const glm::mat4& viewProjection, double now)
{
	// 로비용 시범 경기는 시간으로 자세를 정한다. 실제 경기의 공과 주자 상태는 건드리지 않는다.
	constexpr float pitchAt = 1.0f;
	constexpr float contactAt = 1.85f;
	constexpr float fieldAt = 3.55f;
	constexpr float returnAt = 4.05f;
	constexpr float resetAt = 5.0f;
	const float time = static_cast<float>(std::fmod(now, 7.0));
	const glm::vec3 mouth = pitchingMachine.MouthPosition();
	const glm::vec3 plate(0.0f, Ball::PlateHeight(Ball::PitchType::Fastball), 0.0f);
	const glm::vec3 fieldedBall(8.9f, 0.43f, -15.1f);

	pitcher.Draw(shaderProgramID, viewProjection, false);
	pitchingMachine.Draw(shaderProgramID, viewProjection);
	for (const FielderPatrol& patrol : fielderPatrols)
	{
		const FielderPose pose = getFielderPose(patrol, now);
		if (&patrol == &fielderPatrols[6] && time >= contactAt)
		{
			const glm::vec3 catchSpot(fieldedBall.x, pose.position.y, fieldedBall.z);
			const float approach = glm::smoothstep(contactAt, fieldAt, time);
			const float retreat = glm::smoothstep(returnAt, resetAt + 0.5f, time);
			const glm::vec3 position = glm::mix(pose.position, catchSpot, approach * (1.0f - retreat));
			const glm::vec3 direction = time < fieldAt ? catchSpot - pose.position :
				time < returnAt ? -catchSpot : pose.position - catchSpot;
			drawRunningFigure(viewProjection, true, position, direction, time,
				time < fieldAt || (time > returnAt && retreat < 1.0f));
			continue;
		}
		const float yaw = glm::degrees(std::atan2(pose.forward.x, pose.forward.z));
		drawMesh(shaderProgramID, fielder, placeOnField(pose.position, yaw, PLAYER_SCALE), viewProjection);
	}

	constexpr float runAt = contactAt + 0.14f;
	if (time < runAt || time >= resetAt + 0.8f)
	{
		Batter preview = batter;
		constexpr double previewStart = 2.0;
		preview.StartSwing(previewStart, false);
		const double swingTime = time >= resetAt + 0.8f ? 0.0 : previewStart + time - (contactAt - 0.10f);
		preview.Draw(shaderProgramID, viewProjection, swingTime, 0, false);
	}
	else
	{
		const float progress = glm::clamp((time - runAt) / 1.50f, 0.0f, 1.0f);
		const float exit = glm::clamp((time - resetAt) / 0.8f, 0.0f, 1.0f);
		const glm::vec3 dugout(8.15f, 0.02f, -4.0f);
		const glm::vec3 position = glm::mix(glm::mix(batter.Position(), bases[1], progress), dugout, exit);
		const glm::vec3 direction = exit > 0.0f ? dugout - bases[1] : bases[1] - batter.Position();
		drawRunningFigure(viewProjection, false, position, direction, time, progress < 1.0f || exit > 0.0f);
	}

	if (time < pitchAt || time >= resetAt) return;
	glm::vec3 position;
	if (time < contactAt)
		position = glm::mix(mouth, plate, (time - pitchAt) / (contactAt - pitchAt));
	else if (time < fieldAt)
	{
		const float progress = (time - contactAt) / (fieldAt - contactAt);
		position = glm::mix(plate, fieldedBall, progress);
		position.y += 3.6f * std::sin(glm::pi<float>() * progress);
	}
	else
	{
		const float progress = std::max(0.0f, (time - returnAt) / (resetAt - returnAt));
		position = glm::mix(fieldedBall, mouth, progress);
		position.y += 1.7f * std::sin(glm::pi<float>() * progress);
	}
	// 공전 카메라 거리에서도 공이 보이도록 로비에서만 조금 크게 그린다.
	drawMesh(shaderProgramID, fireworkSpark, placeOnField(position, time * 360.0f, 0.83f), viewProjection);
}

void drawLobby(double now)
{
	GLFWwindow* window = glfwGetCurrentContext();
	glfwGetFramebufferSize(window, &width, &height);
	if (width <= 0 || height <= 0) return;
	const float screenWidth = static_cast<float>(width);
	const float screenHeight = static_cast<float>(height);
	const float aspect = screenWidth / screenHeight;
	glViewport(0, 0, width, height);
	glClearColor(0.09f, 0.12f, 0.16f, 1.0f);
	glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
	glUseProgram(shaderProgramID);
	glUniform1i(glGetUniformLocation(shaderProgramID, "depthPass"), GL_FALSE);
	glUniform1i(glGetUniformLocation(shaderProgramID, "useShadowMap"), GL_FALSE);
	glUniform1i(glGetUniformLocation(shaderProgramID, "receiveBallShadow"), GL_FALSE);
	glUniform3fv(glGetUniformLocation(shaderProgramID, "lightPositions[0]"), 4, lightPositions);

	// 경기장의 가운데를 향한 채 약 70초에 한 바퀴 돈다.
	const glm::vec3 center(0.0f, 0.0f, -20.5f);
	const float angle = 0.46f + static_cast<float>(std::fmod(now * 0.09, glm::two_pi<double>()));
	const float distance = 92.0f * std::max(1.0f, 1.15f / aspect);
	const glm::vec3 eye = center + glm::vec3(distance * std::sin(angle), 0.54f * distance,
		distance * std::cos(angle));
	const glm::mat4 view = glm::lookAt(eye, center, glm::vec3(0.0f, 1.0f, 0.0f));
	const glm::mat4 projection = glm::perspective(glm::radians(43.0f), aspect, 0.5f, distance + 300.0f);
	const glm::mat4 viewProjection = projection * view;
	drawMesh(shaderProgramID, lobbyTable, glm::mat4(1.0f), viewProjection);
	drawMesh(shaderProgramID, stadium, glm::mat4(1.0f), viewProjection);
	drawLobbyGame(viewProjection, now);

	const glm::mat4 screen = glm::ortho(0.0f, screenWidth, 0.0f, screenHeight, -1.0f, 1.0f);
	const GLint unlitLocation = glGetUniformLocation(shaderProgramID, "unlit");
	const GLint colorLocation = glGetUniformLocation(shaderProgramID, "sparkColor");
	glDisable(GL_DEPTH_TEST);
	glEnable(GL_BLEND);
	glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
	glUniform1i(unlitLocation, GL_TRUE);
	const auto rect = [&](glm::vec4 bounds, const glm::vec3& color, GLuint texture)
	{
		Mesh quad = uiQuad;
		quad.texture = texture;
		glUniform3fv(colorLocation, 1, glm::value_ptr(color));
		const glm::mat4 model = glm::scale(glm::translate(glm::mat4(1.0f),
			glm::vec3(bounds.x, bounds.y, 0.0f)), glm::vec3(bounds.z, bounds.w, 1.0f));
		drawMesh(shaderProgramID, quad, model, screen);
	};
	const glm::vec3 noTint(0.0f);
	const GLuint title = lobbyTitle != 0 ? lobbyTitle : uiTitle;
	const float titleWidth = std::min({screenWidth * 0.83f, screenHeight * 0.90f, 870.0f});
	const float titleHeight = titleWidth * (lobbyTitle != 0 ? 1.0f / 3.0f : 110.0f / 900.0f);
	if (title != 0)
		rect({(screenWidth - titleWidth) * 0.5f, screenHeight * 0.98f - titleHeight,
			titleWidth, titleHeight}, noTint, title);

	const glm::vec4 button = lobbyPlayRect(screenWidth, screenHeight);
	const bool hovered = cursorOnPlayButton(window, button);
	rect({button.x, button.y - 5.0f, button.z, button.w}, {0.09f, 0.11f, 0.17f}, 0);
	rect(button, {0.98f, 0.87f, 0.68f}, 0);
	const float inset = button.w * 0.075f;
	rect({button.x + inset, button.y + inset, button.z - 2.0f * inset, button.w - 2.0f * inset},
		hovered ? glm::vec3(0.81f, 0.24f, 0.19f) : glm::vec3(0.62f, 0.13f, 0.13f), 0);
	if (lobbyPlayLabel != 0)
		rect(button, noTint, lobbyPlayLabel);

	glUniform3f(colorLocation, 0.0f, 0.0f, 0.0f);
	glUniform1i(unlitLocation, GL_FALSE);
	glDisable(GL_BLEND);
	glEnable(GL_DEPTH_TEST);
	glBindVertexArray(0);
}

void keyCallback(GLFWwindow* window, int key, int, int action, int)
{
	if (action != GLFW_PRESS) return;

	if (key == GLFW_KEY_ESCAPE)
	{
		Sound::Play(Sfx::UiMove);
		if (pauseMenuOpen) closePauseMenu();
		else
		{
			pauseStartedAt = glfwGetTime();
			pauseMenuOpen = true;
			pauseMenuSelection = 0;
			const PitchKeys& keys = redBatting ? PITCH_KEYS_1P : PITCH_KEYS_2P;
			pausedStance = glfwGetKey(window, keys.right) - glfwGetKey(window, keys.left);
			pitchingMachine.SuspendInput();
		}
		return;
	}
	if (pauseMenuOpen)
	{
		if (key == GLFW_KEY_UP || key == GLFW_KEY_W || key == GLFW_KEY_DOWN || key == GLFW_KEY_S) Sound::Play(Sfx::UiMove);
		if (key == GLFW_KEY_UP || key == GLFW_KEY_W) pauseMenuSelection = (pauseMenuSelection + 2) % 3;
		else if (key == GLFW_KEY_DOWN || key == GLFW_KEY_S) pauseMenuSelection = (pauseMenuSelection + 1) % 3;
		else if (key == GLFW_KEY_ENTER || key == GLFW_KEY_KP_ENTER || key == GLFW_KEY_SPACE)
			activatePauseMenu(window, pauseMenuSelection);
		return;
	}
	if (key == GLFW_KEY_Q)
	{
		glfwSetWindowShouldClose(window, GLFW_TRUE);
		return;
	}
	if (matchFinished) return;
	int menuNumber = 0;
	if (key >= GLFW_KEY_1 && key <= GLFW_KEY_5) menuNumber = key - GLFW_KEY_1 + 1;
	if (key >= GLFW_KEY_KP_1 && key <= GLFW_KEY_KP_5) menuNumber = key - GLFW_KEY_KP_1 + 1;
	if (inLobby)
	{
		if (menuNumber != 0)
			startMatch(menuNumber);
		else if (key == GLFW_KEY_ENTER || key == GLFW_KEY_KP_ENTER || key == GLFW_KEY_SPACE)
			openTeamSelect();
		return;
	}
	if (choosingTeams)
	{
		// 1P: A/D, 2P: ←/→ 로 팀을 바꾸고, 서로 다른 팀일 때 Enter(또는 Space)로 시작한다.
		const int count = static_cast<int>(teams.size());
		if (key == GLFW_KEY_A || key == GLFW_KEY_D || key == GLFW_KEY_LEFT || key == GLFW_KEY_RIGHT) Sound::Play(Sfx::UiMove);
		if (key == GLFW_KEY_A) teamChoice[0] = (teamChoice[0] + count - 1) % count;
		if (key == GLFW_KEY_D) teamChoice[0] = (teamChoice[0] + 1) % count;
		if (key == GLFW_KEY_LEFT) teamChoice[1] = (teamChoice[1] + count - 1) % count;
		if (key == GLFW_KEY_RIGHT) teamChoice[1] = (teamChoice[1] + 1) % count;
		if (menuNumber != 0)
			startMatch(menuNumber);
		else if (key == GLFW_KEY_ENTER || key == GLFW_KEY_KP_ENTER || key == GLFW_KEY_SPACE)
			startMatch();
		applyTeamUniforms();
		return;
	}
	const double now = gameTime();
	if (changingSides(now) || batterEntering(now)) return;
	const PitchKeys& battingKeys = redBatting ? PITCH_KEYS_1P : PITCH_KEYS_2P;
	if (key == battingKeys.fastball || key == battingKeys.breaking)
	{
		if (batter.StartSwing(now, key == battingKeys.breaking))
		{
			Sound::Play(Sfx::Swing);
			if (ball.InFlight() && !ball.WasBatted()) swungAtPitch = true;
		}
	}
}

void applyTeamUniforms()
{
	if (teams.size() < 2) return;
	SetUniformTexture(0, teams[teamChoice[0]].home);
	SetUniformTexture(1, teams[teamChoice[1]].away);
}

// 팀 선택 화면은 화면 픽셀 좌표(왼쪽 아래 0, 0)를 쓴다.
void drawTeamSelect()
{
	glfwGetFramebufferSize(glfwGetCurrentContext(), &width, &height);
	const float screenWidth = static_cast<float>(width), screenHeight = static_cast<float>(height);
	if (screenWidth <= 0.0f || screenHeight <= 0.0f) return;
	glViewport(0, 0, width, height);
	glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
	glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
	const glm::mat4 screen = glm::ortho(0.0f, screenWidth, 0.0f, screenHeight, -1.0f, 1.0f);
	glDisable(GL_DEPTH_TEST);
	glDisable(GL_CULL_FACE);
	glEnable(GL_BLEND);
	glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
	glUseProgram(shaderProgramID);
	const GLint unlitLocation = glGetUniformLocation(shaderProgramID, "unlit");
	const GLint colorLocation = glGetUniformLocation(shaderProgramID, "sparkColor");
	glUniform1i(unlitLocation, GL_TRUE);
	glUniform1i(glGetUniformLocation(shaderProgramID, "receiveBallShadow"), GL_FALSE);

	// color가 0이 아니면 그 색으로 칠하고, 0이면 texture 그림을 그대로 붙인다.
	const auto rect = [&](float x, float y, float w, float h, const glm::vec3& color, GLuint texture)
	{
		Mesh quad = uiQuad;
		quad.texture = texture; // 빌려 쓰는 텍스처라 이 복사본은 지우지 않는다
		glUniform3fv(colorLocation, 1, glm::value_ptr(color));
		const glm::mat4 model = glm::scale(glm::translate(glm::mat4(1.0f), glm::vec3(x, y, 0.0f)), glm::vec3(w, h, 1.0f));
		drawMesh(shaderProgramID, quad, model, screen);
	};
	const glm::vec3 none(0.0f), panel(0.05f, 0.07f, 0.12f), red(0.80f, 0.22f, 0.19f), blue(0.16f, 0.36f, 0.80f);

	const float titleWidth = glm::min(screenWidth * 0.45f, 480.0f);
	const float titleHeight = titleWidth * 110.0f / 900.0f;
	rect((screenWidth - titleWidth) * 0.5f, screenHeight * 0.86f - titleHeight - 12.0f, titleWidth, titleHeight, none, uiTitle);

	// 로고를 한 줄로 놓고, 1P가 고른 팀은 빨간 테두리, 2P가 고른 팀은 파란 테두리를 두른다.
	const int count = static_cast<int>(teams.size());
	const float slot = glm::min(270.0f, screenWidth * 0.92f / count);
	const float logoWidth = slot * 0.84f, logoHeight = logoWidth / teamLogoAspect;
	const float logoY = screenHeight * 0.5f - logoHeight * 0.5f;
	const auto logoX = [&](int index) { return (screenWidth - count * slot) * 0.5f + index * slot + (slot - logoWidth) * 0.5f; };
	const float outer = 14.0f, inner = 7.0f;
	const float frame2P = teamChoice[0] == teamChoice[1] ? inner : outer;
	rect(logoX(teamChoice[0]) - outer, logoY - outer, logoWidth + 2 * outer, logoHeight + 2 * outer, red, 0);
	rect(logoX(teamChoice[1]) - frame2P, logoY - frame2P, logoWidth + 2 * frame2P, logoHeight + 2 * frame2P, blue, 0);
	// 테두리 안쪽은 바탕색으로 다시 칠해, 투명한 로고 뒤로 테두리 색이 비치지 않게 한다.
	rect(logoX(teamChoice[0]), logoY, logoWidth, logoHeight, panel, 0);
	rect(logoX(teamChoice[1]), logoY, logoWidth, logoHeight, panel, 0);
	for (int index = 0; index < count; ++index) rect(logoX(index), logoY, logoWidth, logoHeight, none, teams[index].logo);

	// 1P 표시는 로고 위, 2P 표시는 로고 아래
	const float labelWidth = 110.0f, labelHeight = labelWidth * 70.0f / 160.0f;
	rect(logoX(teamChoice[0]) + (logoWidth - labelWidth) * 0.5f, logoY + logoHeight + outer + 10.0f, labelWidth, labelHeight, none, uiLabel1P);
	rect(logoX(teamChoice[1]) + (logoWidth - labelWidth) * 0.5f, logoY - outer - 10.0f - labelHeight, labelWidth, labelHeight, none, uiLabel2P);

	const float helpWidth = glm::min(screenWidth * 0.9f, 1100.0f);
	const float helpHeight = helpWidth * 90.0f / 1400.0f;
	rect((screenWidth - helpWidth) * 0.5f, screenHeight * 0.14f, helpWidth, helpHeight, none, uiHelp);
	const glm::vec4 play = teamPlayRect(screenWidth, screenHeight);
	const bool canPlay = teamChoice[0] != teamChoice[1];
	const bool hovered = cursorOnPlayButton(glfwGetCurrentContext(), play);
	const glm::vec3 buttonColor = !canPlay ? glm::vec3(0.25f, 0.28f, 0.34f) :
		hovered ? glm::vec3(0.81f, 0.24f, 0.19f) : glm::vec3(0.62f, 0.13f, 0.13f);
	rect(play.x, play.y, play.z, play.w, buttonColor, 0);
	if (lobbyPlayLabel != 0)
		rect(play.x, play.y, play.z, play.w, none, lobbyPlayLabel);

	glUniform3f(colorLocation, 0.0f, 0.0f, 0.0f);
	glUniform1i(unlitLocation, GL_FALSE);
	glEnable(GL_DEPTH_TEST);
	glEnable(GL_CULL_FACE);
	glDisable(GL_BLEND);
	glBindVertexArray(0);
}
