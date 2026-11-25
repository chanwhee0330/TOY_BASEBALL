#include "Mesh.h"

#include <cstddef>
#include <iostream>
#include <vector>

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

#include "Model.h"
#include "Texture.h"

namespace
{
	GLuint uniformTextures[2]{}; // 빨강·파랑 유니폼 (팀 선택에 따라 바뀐다)
}

void SetUniformTexture(int side, GLuint texture)
{
	if (side == 0 || side == 1) uniformTextures[side] = texture;
}

bool InitBuffer(const std::filesystem::path& modelPath, Mesh& mesh)
{
	std::vector<Vertex> vertices;
	std::filesystem::path texturePath;
	if (!read_obj_file(modelPath, vertices, &texturePath, &mesh.uniformSide)) return false;
	if (!texturePath.empty())
	{
		mesh.texture = LoadTexture(texturePath);
		if (mesh.texture == 0) return false;
	}
	mesh.vertexCount = static_cast<GLsizei>(vertices.size());

	glGenVertexArrays(1, &mesh.VAO);
	glBindVertexArray(mesh.VAO);
	glGenBuffers(1, &mesh.VBO);
	glBindBuffer(GL_ARRAY_BUFFER, mesh.VBO);
	glBufferData(GL_ARRAY_BUFFER, sizeof(Vertex) * vertices.size(), vertices.data(), GL_STATIC_DRAW);

	//--- 정점 위치, 재질색, 법선, 발광색, 텍스처 좌표를 vertex.glsl에 전달한다.
	glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), nullptr);
	glEnableVertexAttribArray(0);
	glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, color)));
	glEnableVertexAttribArray(1);
	glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, normal)));
	glEnableVertexAttribArray(2);
	glVertexAttribPointer(3, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, emission)));
	glEnableVertexAttribArray(3);
	glVertexAttribPointer(4, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, uv)));
	glEnableVertexAttribArray(4);
	glBindVertexArray(0);

	std::cout << modelPath.filename().string() << " loaded: " << mesh.vertexCount / 3 << " triangles\n";
	return true;
}

bool InitQuad(Mesh& mesh)
{
	const glm::vec3 white(1.0f), normal(0, 0, 1), black(0.0f);
	const Vertex corners[4] = {
		{{0, 0, 0}, white, normal, black, {0, 0}}, {{1, 0, 0}, white, normal, black, {1, 0}},
		{{1, 1, 0}, white, normal, black, {1, 1}}, {{0, 1, 0}, white, normal, black, {0, 1}},
	};
	const Vertex vertices[6] = {corners[0], corners[1], corners[2], corners[0], corners[2], corners[3]};
	mesh.vertexCount = 6;
	glGenVertexArrays(1, &mesh.VAO);
	glBindVertexArray(mesh.VAO);
	glGenBuffers(1, &mesh.VBO);
	glBindBuffer(GL_ARRAY_BUFFER, mesh.VBO);
	glBufferData(GL_ARRAY_BUFFER, sizeof(vertices), vertices, GL_STATIC_DRAW);
	glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), nullptr);
	glEnableVertexAttribArray(0);
	glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, color)));
	glEnableVertexAttribArray(1);
	glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, normal)));
	glEnableVertexAttribArray(2);
	glVertexAttribPointer(3, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, emission)));
	glEnableVertexAttribArray(3);
	glVertexAttribPointer(4, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, uv)));
	glEnableVertexAttribArray(4);
	glBindVertexArray(0);
	return true;
}

void DeleteBuffer(Mesh& mesh)
{
	if (mesh.VBO != 0) glDeleteBuffers(1, &mesh.VBO);
	if (mesh.VAO != 0) glDeleteVertexArrays(1, &mesh.VAO);
	if (mesh.texture != 0) glDeleteTextures(1, &mesh.texture);
	mesh = {};
}

void drawMesh(GLuint shaderProgramID, const Mesh& mesh, const glm::mat4& model, const glm::mat4& viewProjection)
{
	const glm::mat4 transform = viewProjection * model;
	GLint location = glGetUniformLocation(shaderProgramID, "modelTransform");
	glUniformMatrix4fv(location, 1, GL_FALSE, glm::value_ptr(transform));
	location = glGetUniformLocation(shaderProgramID, "model");
	glUniformMatrix4fv(location, 1, GL_FALSE, glm::value_ptr(model));

	// 텍스처가 있는 모델은 1번 텍스처 자리에 묶는다 (0번은 그림자 맵이 쓴다).
	// 선수 인형은 지금 그 팀이 입는 유니폼 텍스처를 쓴다.
	const GLuint texture = mesh.texture != 0 ? mesh.texture : mesh.uniformSide >= 0 ? uniformTextures[mesh.uniformSide] : 0;
	const GLint useTexture = glGetUniformLocation(shaderProgramID, "useTexture");
	if (texture != 0)
	{
		glActiveTexture(GL_TEXTURE1);
		glBindTexture(GL_TEXTURE_2D, texture);
		glUniform1i(glGetUniformLocation(shaderProgramID, "diffuseTexture"), 1);
		glActiveTexture(GL_TEXTURE0);
	}
	glUniform1i(useTexture, texture != 0);

	glBindVertexArray(mesh.VAO);
	glDrawArrays(GL_TRIANGLES, 0, mesh.vertexCount);
	glUniform1i(useTexture, GL_FALSE);
}

glm::mat4 placeOnField(const glm::vec3& position, float yawDegrees, float scale)
{
	glm::mat4 model = glm::translate(glm::mat4(1.0f), position);
	model = glm::rotate(model, glm::radians(yawDegrees), glm::vec3(0, 1, 0));
	return glm::scale(model, glm::vec3(scale));
}
