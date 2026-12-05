#include "Ball.h"
#include "Sound.h"

#include <string_view>

#include <cmath>
#include <iostream>
#include <iterator>

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

#include "Player.h"

namespace
{
	// ball.obj는 반지름 0.30 단위. 화면에서 잘 보이도록 선수 머리(반지름 0.32)와 같은 크기로 키운다.
	constexpr float BALL_SCALE = PLAYER_HEAD_RADIUS * PLAYER_SCALE / 0.30f;
	// 변화구가 꺾이는 크기와 꺾이는 시점.
	// 목표보다 BREAK_DROP만큼 높은 곳을 향하다가 -BREAK_DROP * s^BREAK_POWER 만큼 떨어진다.
	// 1.8m, 4제곱이면 홈까지 60% 쯤 왔을 때 땅에서 약 1.76m로 가장 높고, 홈까지 약 1m를 뚝 떨어진다.
	constexpr float BREAK_DROP = meters(1.8f);
	constexpr float BREAK_POWER = 4.0f;
	// 좌우로 조준한 공이 옆으로 꺾이는 시점. 4제곱이면 홈까지 절반 왔을 때 옆으로 6%만 가 있고,
	// 75%에서 32%, 90%에서 66%로 뒤쪽에서 휙 꺾인다.
	constexpr float SWERVE_POWER = 4.0f;
	// 공이 포수 뒤 이만큼(z)까지 가면 투구를 끝낸다
	constexpr float END_Z = 2.5f;
	// 잔상: 공이 이만큼 움직일 때마다 위치를 남기고, 최근 TRAIL_COUNT개를 점점 작게 그린다.
	constexpr float TRAIL_SPACING = 0.07f;
	constexpr std::size_t TRAIL_COUNT = 9;
	// 잔상 색은 구종과 상관없이 같다 (색으로 구종을 미리 알려 주지 않는다).
	const glm::vec3 TRAIL_COLOR(0.78f, 0.90f, 1.00f); // 옅은 하늘색
	// 회전 속도 (라디안/초). 실제(초당 30바퀴 이상)보다 훨씬 느리게 해야 화면에서 도는 게 보인다.
	constexpr float FASTBALL_SPIN = -9.0f; // 백스핀
	constexpr float BREAKING_SPIN = 14.0f; // 톱스핀 (아래로 떨어지는 쪽으로 구른다)
	constexpr float BATTED_SPIN = -20.0f;
	constexpr float BALL_RADIUS = BALL_SCALE * 0.30f;
	constexpr float GRAVITY = meters(9.81f);
	constexpr float GROUND_RESTITUTION = 0.28f;
	constexpr float BOUNCE_SPEED_THRESHOLD = meters(0.65f);
	constexpr float LANDING_FRICTION = 0.45f;
	// 잔디 위에서는 약한 타구라도 몇 초 안에 감속이 눈에 띄도록 한다.
	constexpr float ROLL_DECELERATION = meters(3.4f);
	constexpr float ROLL_STOP_SPEED = meters(0.18f);
	constexpr double PERFECT_TIMING_SECONDS = 0.005;
	// 경기장 모델의 외야 펜스 안쪽 반지름과 상단 높이.
	constexpr float FENCE_RADIUS = 27.0f;
	constexpr float FENCE_TOP_Y = 1.7f;
	constexpr const char* FENCE_RESULTS[] = {
		"TRIPLE", "DOUBLE", "SINGLE", "HOME RUN!", "SINGLE", "DOUBLE", "TRIPLE"
	};

	int FenceZone(const glm::vec3& contact)
	{
		const float angle = glm::degrees(std::atan2(contact.x, -contact.z));
		constexpr int zoneCount = static_cast<int>(std::size(FENCE_RESULTS));
		const int zone = glm::clamp(static_cast<int>((angle + 45.0f) * zoneCount / 90.0f), 0, zoneCount - 1);
		return zone;
	}
}

bool Ball::Init(const std::filesystem::path& modelDirectory)
{
	// 야구공 모델. ball.mtl의 map_Kd(ball.png) 실밥 텍스처를 입힌다.
	return InitBuffer(modelDirectory / "ball.obj", mesh);
}

float Ball::Radius()
{
	return BALL_RADIUS;
}

void Ball::ResolveFielding(bool touchedDefense)
{
	if (!IsFieldable() || (!touchedDefense && velocity != glm::vec3(0.0f))) return;

	// 경기장 모델과 동일하게 마운드 중심에서 내야 흙의 바깥 경계까지 판정한다.
	constexpr float moundZ = -6.05f;
	constexpr float infieldRadius = 9.5f;
	const glm::vec2 fromMound(position.x, position.z - moundZ);
	const bool infield = glm::dot(fromMound, fromMound) <= infieldRadius * infieldRadius;
	basesAwarded = touchedDefense || infield ? 0 : 1;
	if (touchedDefense) Sound::Play(Sfx::Pocket);
	std::cout << "  " << (basesAwarded == 0 ? "OUT" : "SINGLE") << '\n';
	velocity = glm::vec3(0.0f);
	flying = false;
}

void Ball::Draw(GLuint shaderProgramID, const glm::mat4& viewProjection) const
{
	if (!flying) return;
	// 날아가는 방향(-Z → +Z)에 수직인 X축으로 굴린다.
	const glm::mat4 model = glm::rotate(placeOnField(position, 0.0f, BALL_SCALE), spinAngle, glm::vec3(1, 0, 0));
	drawMesh(shaderProgramID, mesh, model, viewProjection);
}

void Ball::DrawTrail(GLuint shaderProgramID, const glm::mat4& viewProjection) const
{
	if (!flying || batted || trail.empty()) return;

	// 셰이더의 sparkColor를 쓰면 조명 없이 한 색으로 칠해진다 (홈런 불꽃과 같은 방식).
	const GLint colorLocation = glGetUniformLocation(shaderProgramID, "sparkColor");
	glUniform3fv(colorLocation, 1, glm::value_ptr(TRAIL_COLOR));
	for (std::size_t index = 0; index < trail.size(); ++index)
	{
		// 공에 가까울수록 크고, 멀수록 작아진다.
		const float size = 0.85f - 0.6f * static_cast<float>(index + 1) / static_cast<float>(TRAIL_COUNT);
		drawMesh(shaderProgramID, mesh, placeOnField(trail[index], 0.0f, BALL_SCALE * size), viewProjection);
	}
	glUniform3f(colorLocation, 0.0f, 0.0f, 0.0f);
}

void Ball::Delete()
{
	DeleteBuffer(mesh);
}

void Ball::Launch(const glm::vec3& from, const glm::vec3& to, float unitsPerSecond, PitchType pitchType)
{
	start = from;
	target = to;
	speed = unitsPerSecond;
	type = pitchType;
	drop = type == PitchType::Breaking ? BREAK_DROP : 0.0f;
	progress = 0.0f;
	position = start;
	flying = true;
	batted = false;
	basesAwarded = -1;
	clearedFence = false;
	reportedCrossing = false;
	plateCrossingFraction = -1.0f;
	spinAngle = 0.0f;
	trail.clear();
}

bool Ball::TryHit(PitchType swingType, int stance, double timingError, double timingWindow)
{
	if (!flying || batted || plateCrossingFraction < 0.0f
		|| std::abs(target.y - PlateHeight(type)) > BALL_RADIUS)
	{
		return false;
	}

	constexpr float LANE_THRESHOLD = meters(0.40f);
	const int pitchLane = (target.x > LANE_THRESHOLD) - (target.x < -LANE_THRESHOLD);
	const float alignment = 1.0f - 0.5f * static_cast<float>(std::abs(stance - pitchLane));
	const float timingOffset = static_cast<float>(timingError / timingWindow);
	const float power = alignment * alignment * (1.0f - std::abs(timingOffset));

	// 타석이 공의 좌우 코스와 맞고 타이밍이 좋을수록 높고 빠르게 날아간다.
	// 빠른 스윙은 -X, 늦은 스윙은 +X로 보낸다.
	const float angle = glm::radians(44.0f * timingOffset);
	float horizontalSpeed = glm::mix(4.0f, 10.0f, power);
	float lift = glm::mix(1.3f, 4.0f, power);
	const char* result = alignment == 1.0f ? "squared up" : "weak contact";
	if (swingType == type && stance == pitchLane && std::abs(timingError) <= PERFECT_TIMING_SECONDS)
	{
		horizontalSpeed = 15.0f;
		lift = 5.4f;
		result = "perfect contact";
	}
	else if (swingType != type)
	{
		horizontalSpeed *= 0.65f;
		if (type == PitchType::Breaking)
		{
			// 높은 배트가 낮은 공의 윗부분을 눌러 땅볼을 만든다.
			lift = glm::mix(-1.0f, 0.65f, power);
			result = "ground ball";
		}
		else
		{
			// 낮은 배트가 직구의 아랫부분을 받쳐 높이 띄운다.
			lift = glm::mix(4.0f, 6.0f, power);
			horizontalSpeed *= 0.65f;
			result = "pop fly";
		}
	}
	position = target;
	velocity = glm::vec3(glm::sin(angle) * horizontalSpeed, lift,
		-glm::cos(angle) * horizontalSpeed);
	batted = true;
	trail.clear();
	// 결과에 따라 타격음을 고른다: 완벽한 타격은 '따악', 정타는 '탁', 빗맞으면 '툭'.
	const std::string_view contact(result);
	Sound::Play(contact == "perfect contact" ? Sfx::HitPerfect : contact == "squared up" ? Sfx::Hit : Sfx::HitWeak);
	std::cout << "  " << result << ", spray angle " << glm::degrees(angle) << " deg\n";
	return true;
}

// 앞뒤(z): start → target 일정하게.
// 높이(y): 직구는 곧게. 변화구는 목표보다 drop만큼 높은 곳을 향하다가 -drop * s^BREAK_POWER 만큼 떨어져,
//          s = 1에서 정확히 target 높이를 지난다. 높은 제곱이라 홈 가까이에서 갑자기 꺾인다.
// 좌우(x): 좌우로 조준한 공은 s^SWERVE_POWER 만큼만 옆으로 가서, 중간까지는 거의 가운데로 똑바로 오다가
//          뒤쪽에서 휙 꺾여 s = 1에서 정확히 target 좌우 위치를 지난다.
glm::vec3 Ball::PathPoint(float s) const
{
	if (s > 1.0f) return PathPoint(1.0f) + PathTangent(1.0f) * (s - 1.0f); // 홈을 지난 뒤에는 그 방향 그대로 간다
	return {
		start.x + (target.x - start.x) * std::pow(s, SWERVE_POWER),
		start.y + (target.y + drop - start.y) * s - drop * std::pow(s, BREAK_POWER),
		start.z + (target.z - start.z) * s,
	};
}

glm::vec3 Ball::PathTangent(float s) const
{
	if (s > 1.0f) s = 1.0f;
	return {
		(target.x - start.x) * SWERVE_POWER * std::pow(s, SWERVE_POWER - 1.0f),
		(target.y + drop - start.y) - BREAK_POWER * drop * std::pow(s, BREAK_POWER - 1.0f),
		target.z - start.z,
	};
}

void Ball::Update(float deltaTime)
{
	plateCrossingFraction = -1.0f;
	if (!flying) return;
	spinAngle += (batted ? BATTED_SPIN : type == PitchType::Breaking ? BREAKING_SPIN : FASTBALL_SPIN) * deltaTime;

	if (batted)
	{
		constexpr float contactY = GroundHeight + BALL_RADIUS;
		const bool rolling = position.y <= contactY && velocity.y <= 0.0f;
		const glm::vec3 previousPosition = position;
		if (rolling)
		{
			// 구르는 동안 지면 저항이 속력을 줄인다. 정지 시점을 넘겨 적분하지 않는다.
			const float rollingSpeed = glm::length(velocity);
			if (rollingSpeed <= ROLL_STOP_SPEED)
			{
				velocity = glm::vec3(0.0f);
				return;
			}
			const float timeToStop = (rollingSpeed - ROLL_STOP_SPEED) / ROLL_DECELERATION;
			const float rollingTime = glm::min(deltaTime, timeToStop);
			const float nextSpeed = rollingSpeed - ROLL_DECELERATION * rollingTime;
			const glm::vec3 direction = velocity / rollingSpeed;
			position += direction * (0.5f * (rollingSpeed + nextSpeed) * rollingTime);
			velocity = deltaTime >= timeToStop ? glm::vec3(0.0f) : direction * nextSpeed;
		}
		else
		{
			position += velocity * deltaTime;
			position.y -= 0.5f * GRAVITY * deltaTime * deltaTime;
			velocity.y -= GRAVITY * deltaTime;
		}

		if (!clearedFence)
		{
			// 공의 앞면이 펜스에 처음 닿는 지점에서 높이를 확인한다.
			constexpr float contactRadius = FENCE_RADIUS - BALL_RADIUS;
			const float radius = glm::length(glm::vec2(position.x, position.z));
			if (radius >= contactRadius)
			{
				const float previousRadius = glm::length(glm::vec2(previousPosition.x, previousPosition.z));
				if (previousRadius < contactRadius)
				{
					const float fraction = (contactRadius - previousRadius) / (radius - previousRadius);
					const float crossingHeight = glm::mix(previousPosition.y, position.y, fraction);
					clearedFence = crossingHeight - BALL_RADIUS > FENCE_TOP_Y;
					if (!clearedFence)
					{
						position = glm::mix(previousPosition, position, fraction);
						position.y = glm::max(position.y, contactY);
						const int zone = FenceZone(position);
						constexpr int zoneBases[] = {3, 2, 1, 4, 1, 2, 3};
						basesAwarded = zoneBases[zone];
						std::cout << "  " << FENCE_RESULTS[zone] << '\n';
						Sound::Play(Sfx::Fence);
						flying = false;
						return;
					}
					basesAwarded = 4;
					std::cout << "  HOME RUN!\n";
				}
			}
		}
		if (!rolling && position.y <= contactY)
		{
			position.y = contactY;
			if (clearedFence)
			{
				flying = false;
				return;
			}

			// 착지 충격에 비례해 수평 속도를 잃고, 작은 반동은 구름 운동으로 바꾼다.
			const float impactSpeed = -velocity.y;
			// 세게 떨어질수록 크고 낮게 '통' 소리가 난다. 거의 구르는 수준이면 소리를 내지 않는다.
			if (impactSpeed > 0.6f)
				Sound::Play(Sfx::Bounce, glm::clamp(impactSpeed / 6.0f, 0.15f, 1.0f),
					glm::clamp(1.25f - impactSpeed * 0.04f, 0.9f, 1.25f));
			const glm::vec3 horizontalVelocity(velocity.x, 0.0f, velocity.z);
			const float horizontalSpeed = glm::length(horizontalVelocity);
			const float speedRatio = horizontalSpeed > 0.0f
				? glm::max(0.0f, 1.0f - LANDING_FRICTION * impactSpeed / horizontalSpeed)
				: 0.0f;
			velocity = horizontalVelocity * speedRatio;
			const float reboundSpeed = impactSpeed * GROUND_RESTITUTION;
			if (reboundSpeed >= BOUNCE_SPEED_THRESHOLD) velocity.y = reboundSpeed;
		}
		return;
	}

	// 경로 길이가 speed만큼 늘어나도록 진행도를 올린다.
	const float previousZ = position.z;
	const float pathSpeed = glm::length(PathTangent(progress));
	if (pathSpeed > 1e-5f) progress += speed * deltaTime / pathSpeed;
	position = PathPoint(progress);
	// 크게 떨어지는 변화구가 홈을 지난 뒤 땅속으로 들어가지 않게 바닥 위에 둔다.
	position.y = glm::max(position.y, GroundHeight + BALL_RADIUS);

	// 잔상 자리: 마지막으로 남긴 자리에서 TRAIL_SPACING 이상 멀어지면 새로 남긴다.
	if (trail.empty() || glm::length(position - trail.front()) >= TRAIL_SPACING)
	{
		trail.push_front(position);
		if (trail.size() > TRAIL_COUNT) trail.pop_back();
	}

	if (!reportedCrossing && position.z >= 0.0f)
	{
		reportedCrossing = true;
		plateCrossingFraction = -previousZ / (position.z - previousZ);
		const glm::vec3 cross = PathPoint(1.0f);
		std::cout << "  crossed home plate: side " << cross.x * METERS_PER_UNIT << " m, height "
			<< (cross.y - GroundHeight) * METERS_PER_UNIT << " m\n";
	}
	if (position.z > END_Z) flying = false;
}
