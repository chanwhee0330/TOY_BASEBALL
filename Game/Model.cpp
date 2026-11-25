#include "Model.h"

#include <charconv>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <string_view>
#include <unordered_map>

#include <glm/common.hpp>

struct Material
{
	glm::vec3 color{1.0f};
	glm::vec3 emission{0.0f};
	std::filesystem::path texture; // map_Kd
};

bool read_mtl_file(const std::filesystem::path& filename,
	std::unordered_map<std::string, Material>& materials)
{
	std::ifstream file(filename);
	if (!file)
	{
		std::wcerr << L"MTL file not found: " << filename.c_str() << L'\n';
		return false;
	}

	Material* material = nullptr;
	std::string line;
	while (std::getline(file, line))
	{
		std::istringstream row(line);
		std::string type;
		row >> type;
		if (type == "newmtl")
		{
			std::string name;
			if (!(row >> name)) return false;
			material = &materials[name];
		}
		else if (type == "map_Kd")
		{
			if (material == nullptr) return false;
			std::string textureFile;
			if (!(row >> textureFile)) return false;
			material->texture = filename.parent_path() / textureFile;
		}
		else if (type == "Kd" || type == "Ke")
		{
			if (material == nullptr) return false;
			glm::vec3& color = type == "Kd" ? material->color : material->emission;
			if (!(row >> color.r >> color.g >> color.b)) return false;
		}
	}
	return !file.bad();
}

bool read_obj_index(std::string_view token, size_t count, size_t& index)
{
	const auto result = std::from_chars(token.data(), token.data() + token.size(), index);
	if (result.ec != std::errc{} || result.ptr != token.data() + token.size()
		|| index == 0 || index > count)
	{
		return false;
	}
	--index;
	return true;
}

namespace
{
	// 선수 인형(player/fielder/runner_*.obj) 모델 좌표 기준 치수
	constexpr float UNIFORM_WAIST = 0.72f;    // 상의 아래 끝
	constexpr float UNIFORM_SHOULDER = 1.46f; // 상의 위 끝 (이 위는 목깃·모자)
	constexpr float UNIFORM_TORSO_R = 0.42f;  // 몸통 반지름
	constexpr float UNIFORM_ARM_R = 0.445f;   // 이보다 바깥에 꼭짓점이 있는 삼각형은 팔(소매)
	const glm::vec3 UNIFORM_CAP_COLOR(0.12f, 0.16f, 0.28f); // 모자·목깃은 어느 팀이든 남색

	// 유니폼 아틀라스(Tools/make_uniform_textures.ps1) 좌표를 붙인다.
	//   u 0.0 ~ 0.5: 몸통 앞판 (앞에서 본 x 위치를 그대로 옮긴다)
	//   u 0.5 ~ 1.0: 무늬만 있는 천 (등판과 팔)
	//   v: 허리(0)에서 어깨(1)까지
	// 유니폼이 아닌 부분은 uv를 -1로 두어 셰이더가 텍스처를 쓰지 않게 한다.
	void applyUniformCoordinates(std::vector<Vertex>& vertices, const std::vector<size_t>& teamTriangles)
	{
		for (Vertex& vertex : vertices) vertex.uv = glm::vec2(-1.0f);
		for (const size_t first : teamTriangles)
		{
			Vertex* triangle = &vertices[first];
			float lowest = triangle[0].position.y, farthest = 0.0f;
			glm::vec3 center(0.0f);
			for (int corner = 0; corner < 3; ++corner)
			{
				const glm::vec3& p = triangle[corner].position;
				lowest = glm::min(lowest, p.y);
				farthest = glm::max(farthest, glm::length(glm::vec2(p.x, p.z)));
				center += p / 3.0f;
			}
			if (lowest >= UNIFORM_SHOULDER - 0.01f)
			{
				for (int corner = 0; corner < 3; ++corner) triangle[corner].color = UNIFORM_CAP_COLOR;
				continue;
			}
			const bool arm = farthest > UNIFORM_ARM_R;
			const bool back = center.z < 0.0f;
			for (int corner = 0; corner < 3; ++corner)
			{
				const glm::vec3& p = triangle[corner].position;
				const float v = glm::clamp((p.y - UNIFORM_WAIST) / (UNIFORM_SHOULDER - UNIFORM_WAIST), 0.0f, 1.0f);
				const float across = glm::clamp(p.x / UNIFORM_TORSO_R, -1.0f, 1.0f);
				float u = 0.25f + 0.25f * across;                                                   // 앞판
				if (back) u = 0.75f + 0.24f * across;                                               // 등판
				if (arm) u = 0.75f + 0.22f * glm::clamp((p.x + p.z) / 0.7f, -1.0f, 1.0f);          // 소매
				triangle[corner].uv = glm::vec2(u, v);
				triangle[corner].color = glm::vec3(1.0f); // 텍스처 색을 그대로 쓴다
			}
		}
	}
}

bool read_obj_file(const std::filesystem::path& filename, std::vector<Vertex>& vertices,
	std::filesystem::path* texturePath, int* uniformSide)
{
	std::ifstream file(filename);
	if (!file)
	{
		std::wcerr << L"OBJ file not found: " << filename.c_str() << L'\n';
		return false;
	}

	std::vector<glm::vec3> positions;
	std::vector<glm::vec3> normals;
	std::vector<glm::vec2> texcoords;
	std::unordered_map<std::string, Material> materials;
	Material material;
	std::string materialName;
	std::vector<Vertex> modelVertices;
	std::vector<size_t> teamTriangles; // team_* 재질 삼각형의 첫 꼭짓점 번호
	int teamSide = -1;
	size_t lineNumber = 0;
	auto fail = [&](const wchar_t* message)
	{
		std::wcerr << filename.c_str() << L'(' << lineNumber << L"): " << message << L'\n';
		return false;
	};

	std::string line;
	while (std::getline(file, line))
	{
		++lineNumber;
		std::istringstream row(line);
		std::string type;
		row >> type;
		if (type == "v" || type == "vn")
		{
			glm::vec3 value;
			if (!(row >> value.x >> value.y >> value.z)) return fail(L"Invalid vertex or normal.");
			(type == "v" ? positions : normals).push_back(value);
		}
		else if (type == "vt")
		{
			glm::vec2 value;
			if (!(row >> value.x >> value.y)) return fail(L"Invalid texture coordinate.");
			texcoords.push_back(value);
		}
		else if (type == "mtllib")
		{
			std::string materialFile;
			if (!(row >> materialFile) || !read_mtl_file(filename.parent_path() / materialFile, materials))
				return fail(L"Could not read the material file.");
		}
		else if (type == "usemtl")
		{
			std::string name;
			row >> name;
			auto found = materials.find(name);
			if (found == materials.end()) return fail(L"Unknown material.");
			material = found->second;
			materialName = name;
			if (texturePath != nullptr && texturePath->empty() && !material.texture.empty()) *texturePath = material.texture;
		}
		else if (type == "f")
		{
			// 면은 삼각형이며 v/vt/vn에서 위치, 텍스처 좌표, 법선을 사용한다. vt가 비어 있으면(v//vn) (0, 0)으로 둔다.
			for (int corner = 0; corner < 3; ++corner)
			{
				std::string token;
				if (!(row >> token)) return fail(L"A face must have three vertices.");
				const size_t firstSlash = token.find('/');
				const size_t secondSlash = token.rfind('/');
				if (firstSlash == secondSlash) return fail(L"A face vertex must have a normal.");

				size_t positionIndex = 0;
				size_t normalIndex = 0;
				const std::string_view indices(token);
				if (!read_obj_index(indices.substr(0, firstSlash), positions.size(), positionIndex)
					|| !read_obj_index(indices.substr(secondSlash + 1), normals.size(), normalIndex))
				{
					return fail(L"Invalid position or normal index.");
				}
				glm::vec2 uv(0.0f);
				const std::string_view uvIndexText = indices.substr(firstSlash + 1, secondSlash - firstSlash - 1);
				if (!uvIndexText.empty())
				{
					size_t uvIndex = 0;
					if (!read_obj_index(uvIndexText, texcoords.size(), uvIndex)) return fail(L"Invalid texture coordinate index.");
					uv = texcoords[uvIndex];
				}

				modelVertices.push_back({
					positions[positionIndex], material.color, normals[normalIndex], material.emission, uv
				});
			}
			std::string extra;
			if (row >> extra && extra.front() != '#') return fail(L"A face must have three vertices.");
			if (materialName == "team_red" || materialName == "team_blue")
			{
				teamTriangles.push_back(modelVertices.size() - 3);
				teamSide = materialName == "team_red" ? 0 : 1;
			}
		}
	}

	if (file.bad() || modelVertices.empty()) return fail(L"No readable triangles.");
	if (uniformSide != nullptr)
	{
		*uniformSide = teamSide;
		if (teamSide >= 0) applyUniformCoordinates(modelVertices, teamTriangles);
	}
	vertices.swap(modelVertices);
	return true;
}
