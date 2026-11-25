#pragma once

#include <filesystem>
#include <vector>

#include <glm/glm.hpp>

struct Vertex
{
	glm::vec3 position;
	glm::vec3 color;
	glm::vec3 normal;
	glm::vec3 emission;
	glm::vec2 uv; // 텍스처 좌표 (OBJ의 vt). 텍스처가 없는 모델은 쓰지 않는다
};

// texturePath를 넘기면, 면에 쓰인 재질에 map_Kd(텍스처 그림)가 있을 때 그 파일 경로를 채운다.
// uniformSide를 넘기면, 선수 인형처럼 team_red / team_blue 재질이 있는 모델은 그 부분에 유니폼 텍스처 좌표를 붙이고
// 어느 팀 색인지(빨강 0, 파랑 1)를 채운다. 그런 재질이 없으면 -1로 둔다.
bool read_obj_file(const std::filesystem::path& filename, std::vector<Vertex>& vertices,
	std::filesystem::path* texturePath = nullptr, int* uniformSide = nullptr);
