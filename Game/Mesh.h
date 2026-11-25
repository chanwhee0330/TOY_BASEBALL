#pragma once

#include <GL/glew.h>

#include <filesystem>

#include <glm/glm.hpp>

//--- 모델 1 단위 = 3.048m (루 사이 거리 9 단위 = 27.43m)
constexpr float METERS_PER_UNIT = 3.048f;
constexpr float meters(float m) { return m / METERS_PER_UNIT; }

//--- OBJ 하나를 올린 GPU 버퍼
struct Mesh
{
	GLuint VAO = 0;
	GLuint VBO = 0;
	GLsizei vertexCount = 0;
	GLuint texture = 0; // 재질에 map_Kd가 있으면 올린 텍스처 (없으면 0)
	int uniformSide = -1; // 선수 인형이면 팀 색 (빨강 0, 파랑 1). 그 팀 유니폼 텍스처를 입는다
};

bool InitBuffer(const std::filesystem::path& modelPath, Mesh& mesh);
// 화면 위 그림(로고·글자)용 네모 한 장: (0, 0) ~ (1, 1), 텍스처 좌표도 같다. +Z를 바라본다.
bool InitQuad(Mesh& mesh);
void DeleteBuffer(Mesh& mesh);
void drawMesh(GLuint shaderProgramID, const Mesh& mesh, const glm::mat4& model, const glm::mat4& viewProjection);

// 빨강(0)·파랑(1) 쪽 선수 인형이 입을 유니폼 텍스처를 바꾼다. 텍스처는 부르는 쪽이 갖고 지운다.
void SetUniformTexture(int side, GLuint texture);

// 위치로 옮기고 Y축으로 돌린 뒤 크기를 맞춘다 (각도는 도 단위).
glm::mat4 placeOnField(const glm::vec3& position, float yawDegrees, float scale = 1.0f);
