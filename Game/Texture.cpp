#include <Windows.h>
#include <wincodec.h>

#include "Texture.h"

#include <cstdint>
#include <iostream>
#include <utility>
#include <vector>

#pragma comment(lib, "windowscodecs.lib")
#pragma comment(lib, "ole32.lib")

namespace
{
	// COM 객체를 다 쓰면 Release를 부르도록 감싼다.
	template <typename T>
	struct ComPtr
	{
		T* pointer = nullptr;
		~ComPtr() { if (pointer != nullptr) pointer->Release(); }
		T** operator&() { return &pointer; }
		T* operator->() const { return pointer; }
		T* get() const { return pointer; }
	};

	// 그림 파일을 위에서 아래 순서의 RGBA 8비트 픽셀로 읽는다.
	bool readPixels(const std::filesystem::path& imagePath, std::vector<std::uint8_t>& pixels, UINT& width, UINT& height)
	{
		ComPtr<IWICImagingFactory> factory;
		ComPtr<IWICBitmapDecoder> decoder;
		ComPtr<IWICBitmapFrameDecode> frame;
		ComPtr<IWICFormatConverter> converter;
		if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory)))
			|| FAILED(factory->CreateDecoderFromFilename(imagePath.c_str(), nullptr, GENERIC_READ,
				WICDecodeMetadataCacheOnDemand, &decoder))
			|| FAILED(decoder->GetFrame(0, &frame))
			|| FAILED(factory->CreateFormatConverter(&converter))
			|| FAILED(converter->Initialize(frame.get(), GUID_WICPixelFormat32bppRGBA, WICBitmapDitherTypeNone,
				nullptr, 0.0, WICBitmapPaletteTypeCustom))
			|| FAILED(converter->GetSize(&width, &height)))
		{
			return false;
		}
		pixels.resize(static_cast<std::size_t>(width) * height * 4);
		return SUCCEEDED(converter->CopyPixels(nullptr, width * 4, static_cast<UINT>(pixels.size()), pixels.data()));
	}
}

GLuint LoadTexture(const std::filesystem::path& imagePath)
{
	// 이미 다른 방식으로 COM이 켜져 있어도(RPC_E_CHANGED_MODE) WIC는 쓸 수 있다.
	const HRESULT comResult = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
	std::vector<std::uint8_t> pixels;
	UINT width = 0, height = 0;
	const bool loaded = readPixels(imagePath, pixels, width, height);
	if (SUCCEEDED(comResult)) CoUninitialize();
	if (!loaded)
	{
		std::wcerr << L"Texture could not be read: " << imagePath.c_str() << L'\n';
		return 0;
	}

	// 그림은 위쪽 줄부터, OpenGL 텍스처 좌표(OBJ의 vt)는 아래쪽이 0이라 위아래를 뒤집어 올린다.
	const std::size_t rowBytes = static_cast<std::size_t>(width) * 4;
	for (UINT row = 0; row < height / 2; ++row)
	{
		std::swap_ranges(pixels.begin() + row * rowBytes, pixels.begin() + (row + 1) * rowBytes,
			pixels.begin() + (height - 1 - row) * rowBytes);
	}

	GLuint texture = 0;
	glGenTextures(1, &texture);
	glBindTexture(GL_TEXTURE_2D, texture);
	glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, static_cast<GLsizei>(width), static_cast<GLsizei>(height), 0,
		GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
	glGenerateMipmap(GL_TEXTURE_2D);
	// 가로(경도)는 공을 한 바퀴 돌아 이어지므로 반복, 세로(위도)는 끝에서 멈춘다.
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	glBindTexture(GL_TEXTURE_2D, 0);

	std::cout << imagePath.filename().string() << " texture loaded: " << width << 'x' << height << '\n';
	return texture;
}
