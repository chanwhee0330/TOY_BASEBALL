#include "Teams.h"

#include <fstream>
#include <iostream>

#include "Texture.h"

std::vector<Team> LoadTeams(const std::filesystem::path& textureDirectory)
{
	std::vector<Team> teams;
	std::ifstream list(textureDirectory / "teams.txt");
	if (!list)
	{
		std::wcerr << L"Team list not found: " << (textureDirectory / "teams.txt").c_str() << L'\n';
		return teams;
	}

	std::string name;
	while (std::getline(list, name))
	{
		if (!name.empty() && name.back() == '\r') name.pop_back();
		if (name.empty()) continue;
		Team team;
		team.name = name;
		team.home = LoadTexture(textureDirectory / ("uniform_" + name + "_home.png"));
		team.away = LoadTexture(textureDirectory / ("uniform_" + name + "_away.png"));
		team.logo = LoadTexture(textureDirectory / ("logo_" + name + ".png"));
		teams.push_back(team);
		if (team.home == 0 || team.away == 0 || team.logo == 0)
		{
			DeleteTeams(teams);
			return teams;
		}
	}
	return teams;
}

void DeleteTeams(std::vector<Team>& teams)
{
	for (Team& team : teams)
	{
		for (GLuint* texture : {&team.home, &team.away, &team.logo})
		{
			if (*texture != 0) glDeleteTextures(1, texture);
		}
	}
	teams.clear();
}
