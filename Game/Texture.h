#pragma once

#include <GL/glew.h>

#include <filesystem>

// PNG·JPG 등 그림 파일을 OpenGL 텍스처로 올린다. 실패하면 0을 돌려준다.
// Windows에 기본으로 들어 있는 WIC(Windows Imaging Component)로 읽으므로 따로 받을 라이브러리가 없다.
GLuint LoadTexture(const std::filesystem::path& imagePath);
