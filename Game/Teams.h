#pragma once

#include <GL/glew.h>

#include <filesystem>
#include <string>
#include <vector>

//--- 고를 수 있는 팀. Tools/make_uniform_textures.ps1 이 만든 텍스처를 쓴다.
struct Team
{
	std::string name; // 파일 이름에 쓰인 팀 이름 (예: roaring_pandas)
	GLuint home = 0;  // 홈 유니폼 (흰 줄무늬)
	GLuint away = 0;  // 원정 유니폼
	GLuint logo = 0;  // 팀 선택 화면에 보여 줄 로고
};

// textureDirectory/teams.txt 에 적힌 순서대로 팀 텍스처를 읽는다. 하나라도 실패하면 빈 목록을 돌려준다.
std::vector<Team> LoadTeams(const std::filesystem::path& textureDirectory);
void DeleteTeams(std::vector<Team>& teams);
