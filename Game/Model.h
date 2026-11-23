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
bool read_obj_file(const std::filesystem::path& filename, std::vector<Vertex>& vertices,
	std::filesystem::path* texturePath = nullptr);
