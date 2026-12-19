#include "stdafx.h"
#include "stdafx.h"
#include <d3d9.h>
#include "TextureLoader.h"
#include <cmath>
#include <algorithm>
#include "RealSpace2.h"
#include "MDebug.h"
#include <vector>
#include <cstdio>

// Define glm::iround for gli (must be before gli includes if gli relies on ADL or specialization, but usually gli includes glm first. Since we saw error in gli headers, maybe glm version is old?)
// Note: gli usually includes glm. If iround is missing, it might be in gtc/integer.hpp.
// Let's rely on defining it in glm namespace.
#include <glm/glm.hpp>
namespace glm {
    template<typename T> int iround(T x) { return static_cast<int>(round(x)); }
}

#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_STATIC
#define STBI_NO_STDIO
#include "stb/stb_image.h"
#include "webp/decode.h"
#undef D3DFMT_R32F
#include "gli/gli.hpp"
#define STB_IMAGE_RESIZE_IMPLEMENTATION
#include "stb/stb_image_resize.h"

// Mock _BitScanReverse for Emscripten/Clang
#ifndef _BitScanReverse
inline char _BitScanReverse(unsigned long* Index, unsigned long Mask)
{
    if (Mask == 0) return 0;
    *Index = 31 - __builtin_clz(Mask);
    return 1;
}
#endif

using namespace RealSpace2;

// Local Equals removed to avoid ambiguity with RMath.h

constexpr auto pool = D3DPOOL_MANAGED;

// Returns the smallest n such that (length >> n) >= 4
static int GetMinimumPower(int length)
{
	unsigned long rightmost_bit;
	if (!_BitScanReverse(&rightmost_bit, length))
	{
		assert(false);
		return 0;
	}
	return rightmost_bit - 2;
}

static int GetNextPowerOfTwo(int v)
{
    unsigned long rightmost_bit;
    int length = sizeof(int) * 8;
    if (!_BitScanReverse(&rightmost_bit, static_cast<unsigned long>(v)))
        return 1;
    
    // Check if v is already a power of 2
    if ((v & (v - 1)) == 0)
        return v;

    return 1 << (rightmost_bit + 1);
}

static int GetInitialMipmapLevel(int width, int height, int levels, float sample_ratio)
{
	// power = smallest integer n such that 2^n <= sample_ratio
	auto power = static_cast<int>(floor(log2(sample_ratio)));
	auto texture_level = std::max(-power, 0);

	// The minimum mipmap level legal for these texture properties, regardless of sample_ratio
	auto min_level = std::min({ GetMinimumPower(width), GetMinimumPower(height), levels - 1 });

	return std::min(min_level, texture_level);
}

static D3DPtr<IDirect3DTexture9> LoadDDS(const void* data, size_t size,
	float sample_ratio, TextureInfo& info)
{
    // printf("LoadDDS: Entry. Data=%p, Size=%lu\n", data, (unsigned long)size);
	D3DPtr<IDirect3DTexture9> ret;

	auto tex = gli::load(static_cast<const char*>(data), size);
	if (tex.empty()) {
        printf("LoadDDS: gli::load failed (empty)\n");
		return nullptr;
    }
    // printf("LoadDDS: gli::load success. Format=%d\n", (int)tex.format());

	if (tex.format() == gli::FORMAT_UNDEFINED) {
        printf("LoadDDS: Format UNDEFINED\n");
		return nullptr;
    }
	auto format = static_cast<D3DFORMAT>(gli::dx{}.translate(tex.format()).D3DFormat);
    // printf("LoadDDS: Translated Format=%d\n", format);

	gli::texture2d tex2D(tex);
	if (tex2D.empty()) {
        printf("LoadDDS: tex2D empty\n");
		return nullptr;
    }

	auto Width = tex2D.extent().x;
	auto Height = tex2D.extent().y;
	auto Levels = tex2D.levels();
    // printf("LoadDDS: W=%d, H=%d, Levels=%lu\n", Width, Height, (unsigned long)Levels);

	// The mipmap level that we will use as the main level for the new texture.
	// The reason for this is resizing: The mipmaps already contain downsampled
	// versions, so using one of these avoids a resize step being done at runtime.
	auto InitialMipmapLevel = GetInitialMipmapLevel(Width, Height, Levels, sample_ratio);
	if (InitialMipmapLevel > 0)
	{
		Width = std::max(Width >> InitialMipmapLevel, 4);
		Height = std::max(Height >> InitialMipmapLevel, 4);
		Levels -= InitialMipmapLevel;
	}

	auto hr = RGetDevice()->CreateTexture(
		Width, Height, Levels,
		0, // Usage
		format, pool, MakeWriteProxy(ret), nullptr);
	if (FAILED(hr)) {
        printf("LoadDDS: CreateTexture failed. HR=%ld\n", hr);
		return nullptr;
    }

	// Copy all mipmap levels after InitialMipmapLevel into the texture
	for (size_t i = 0; i < Levels; ++i)
	{
		D3DLOCKED_RECT LockedRect;
		if (FAILED(ret->LockRect(i, &LockedRect, nullptr, 0)))
			return nullptr;

		auto&& img = tex2D[i + InitialMipmapLevel];
		memcpy(LockedRect.pBits, img.data(), img.size());

		if (FAILED(ret->UnlockRect(i)))
			return nullptr;
	}

	info.Width = Width;
	info.Height = Height;
	info.MipLevels = Levels;
	info.Format = format;

	return ret;
}

static D3DPtr<IDirect3DTexture9> LoadSTB(const void* data, size_t size,
	float sample_ratio, TextureInfo& info)
{
	struct free_deleter {
		void operator()(void* p) const { free(p); } };
	using c_ptr = std::unique_ptr<u8[], free_deleter>;

	D3DPtr<IDirect3DTexture9> ret;
	auto* data_uc = static_cast<const stbi_uc*>(data);

	int Width{}, Height{}, comp{};
	auto Levels = 1;
	auto Usage = 0;

	c_ptr tex_mem = c_ptr{ stbi_load_from_memory(data_uc, size,
		&Width, &Height, &comp, STBI_rgb_alpha) };

	auto* tex_ptr = tex_mem.get();

	if (!(Width && Height && comp && tex_mem))
	{
		assert(false);
		return nullptr;
	}

	c_ptr resized_tex_mem;
	if (!Equals(sample_ratio, 1))
	{
		auto NewWidth = int(Width * sample_ratio);
		auto NewHeight = int(Height * sample_ratio);
		resized_tex_mem = c_ptr{ new u8[NewWidth * NewHeight * 4] };
		if (stbir_resize_uint8(tex_ptr, Width, Height, 0,
			resized_tex_mem.get(), NewWidth, NewHeight, 0, 4))
		{
			Width = NewWidth;
			Height = NewHeight;
			tex_ptr = resized_tex_mem.get();
		}
	}

	D3DFORMAT format;
	if (comp == 4)
		format = D3DFMT_A8R8G8B8;
	else
		format = D3DFMT_X8R8G8B8;

	if (FAILED(RGetDevice()->CreateTexture(Width, Height, Levels, Usage,
		format, pool, MakeWriteProxy(ret), nullptr)))
		return nullptr;

	D3DLOCKED_RECT LockedRect;
	if (FAILED(ret->LockRect(0, &LockedRect, nullptr, 0)))
	{
		assert(false);
		return nullptr;
	}
	auto* ptr = static_cast<unsigned char*>(LockedRect.pBits);
	for (int i{}; i < Width * Height; ++i)
	{
#define SET(offset) *ptr = *(tex_ptr + offset); ++ptr
		// RGBA -> BGRA
		SET(2);
		SET(1);
		SET(0);
		SET(3);
		tex_ptr += 4;
#undef SET
	}
	if (FAILED(ret->UnlockRect(0)))
	{
		assert(false);
		return nullptr;
	}

	info.Width = Width;
	info.Height = Height;
	info.MipLevels = 1;
	info.Format = format;

	return ret;
}

static D3DPtr<IDirect3DTexture9> LoadWebP(const void* data, size_t size,
	float sample_ratio, TextureInfo& info)
{
	int Width{}, Height{};
	auto* rgba = WebPDecodeRGBA(static_cast<const uint8_t*>(data), size, &Width, &Height);
	if (!rgba)
		return nullptr;

	auto* tex_ptr = rgba;

	struct free_deleter {
		void operator()(void* p) const { WebPFree(p); } };
	std::unique_ptr<uint8_t[], free_deleter> guard(rgba);

	// Resize if needed
	struct malloc_deleter {
		void operator()(void* p) const { free(p); } };
	std::unique_ptr<u8[], malloc_deleter> resized_mem;
	if (!Equals(sample_ratio, 1))
	{
		auto NewWidth = int(Width * sample_ratio);
		auto NewHeight = int(Height * sample_ratio);
		resized_mem.reset(new u8[NewWidth * NewHeight * 4]);
		if (stbir_resize_uint8(rgba, Width, Height, 0,
			resized_mem.get(), NewWidth, NewHeight, 0, 4))
		{
			Width = NewWidth;
			Height = NewHeight;
			tex_ptr = resized_mem.get();
		}
	}

	D3DPtr<IDirect3DTexture9> ret;
	auto format = D3DFMT_A8R8G8B8;

	if (FAILED(RGetDevice()->CreateTexture(Width, Height, 1, 0,
		format, pool, MakeWriteProxy(ret), nullptr)))
		return nullptr;

	D3DLOCKED_RECT LockedRect;
	if (FAILED(ret->LockRect(0, &LockedRect, nullptr, 0)))
		return nullptr;

	auto* ptr = static_cast<unsigned char*>(LockedRect.pBits);
	for (int i{}; i < Width * Height; ++i)
	{
		// RGBA -> BGRA
		ptr[0] = tex_ptr[2];
		ptr[1] = tex_ptr[1];
		ptr[2] = tex_ptr[0];
		ptr[3] = tex_ptr[3];
		ptr += 4;
		tex_ptr += 4;
	}

	if (FAILED(ret->UnlockRect(0)))
		return nullptr;

	info.Width = Width;
	info.Height = Height;
	info.MipLevels = 1;
	info.Format = format;

	return ret;
}

// TGA stuff is from the tga.c file in GLFW
struct tga_header_t
{
	int idlen;                 // 1 byte
	int cmaptype;              // 1 byte
	int imagetype;             // 1 byte
	int cmapfirstidx;          // 2 bytes
	int cmaplen;               // 2 bytes
	int cmapentrysize;         // 1 byte
	int xorigin;               // 2 bytes
	int yorigin;               // 2 bytes
	int width;                 // 2 bytes
	int height;                // 2 bytes
	int bitsperpixel;          // 1 byte
	int imageinfo;             // 1 byte
	int _alphabits;            // (derived from imageinfo)
	int _origin;               // (derived from imageinfo)
};

static bool is_tga(const void* data, size_t size)
{
	if (size < 18)
		return false;

	tga_header_t header;
	auto* buf = static_cast<const char*>(data);

	// Interpret header (endian independent parsing)
	header.idlen = (int)buf[0];
	header.cmaptype = (int)buf[1];
	header.imagetype = (int)buf[2];
	header.cmapfirstidx = (int)buf[3] | (((int)buf[4]) << 8);
	header.cmaplen = (int)buf[5] | (((int)buf[6]) << 8);
	header.cmapentrysize = (int)buf[7];
	header.xorigin = (int)buf[8] | (((int)buf[9]) << 8);
	header.yorigin = (int)buf[10] | (((int)buf[11]) << 8);
	header.width = (int)buf[12] | (((int)buf[13]) << 8);
	header.height = (int)buf[14] | (((int)buf[15]) << 8);
	header.bitsperpixel = (int)buf[16];
	header.imageinfo = (int)buf[17];

	return ((header.cmaptype == 0 || header.cmaptype == 1) &&
		(header.imagetype >= 1 && header.imagetype <= 3) ||
		(header.imagetype >= 9 && header.imagetype <= 11)) &&
		(header.bitsperpixel == 8 || header.bitsperpixel == 24 ||
		header.bitsperpixel == 32);
}

enum class FileType
{
	BMP,
	JPG,
	PNG,
	TGA,
	DDS,
	WEBP,
	Unknown,
};

static bool IsFileType(FileType Type, const void* data, size_t size)
{
	const char* magics[] = {
		"BM",
		"\xFF\xD8\xFF",
		"\x89\x50\x4E\x47\x0D\x0A\x1A\x0A",
		nullptr,
		"DDS",
		nullptr,
	};

	if (static_cast<size_t>(Type) >= std::size(magics))
		return false;

	if (Type == FileType::TGA)
		return is_tga(data, size);

	// WebP: "RIFF" + 4 bytes size + "WEBP"
	if (Type == FileType::WEBP)
		return size >= 12 && !memcmp(data, "RIFF", 4)
			&& !memcmp(static_cast<const char*>(data) + 8, "WEBP", 4);

	auto* magic = magics[static_cast<size_t>(Type)];
	auto len = strlen(magic);
	return size >= len && !memcmp(data, magic, len);
};

static FileType GetFileType(const void* data, size_t size, const char* ext)
{
    const unsigned char* bytes = (const unsigned char*)data;
    // printf("GetFileType: Entry. Size=%lu, Ext=%s, First4Bytes=%02X %02X %02X %02X\n", 
    //    (unsigned long)size, ext ? ext : "(null)",
    //    size > 0 ? bytes[0] : 0, size > 1 ? bytes[1] : 0, size > 2 ? bytes[2] : 0, size > 3 ? bytes[3] : 0);

	if (ext)
	{
		FileType SupposedType = FileType::Unknown;
		if (!_stricmp(ext, ".bmp"))
			SupposedType = FileType::BMP;
		if (!_stricmp(ext, ".jpg"))
			SupposedType = FileType::JPG;
		if (!_stricmp(ext, ".png"))
			SupposedType = FileType::PNG;
		if (!_stricmp(ext, ".tga"))
			SupposedType = FileType::TGA;
		if (!_stricmp(ext, ".dds"))
			SupposedType = FileType::DDS;
		if (!_stricmp(ext, ".webp"))
			SupposedType = FileType::WEBP;

		if (IsFileType(SupposedType, data, size)) {
            // printf("GetFileType: Matched Extension %s -> Type %d\n", ext, (int)SupposedType);
			return SupposedType;
        } else {
            // printf("GetFileType: Extension matched %s but IsFileType failed\n", ext);
        }
	}

	for (size_t i{}; i < static_cast<size_t>(FileType::Unknown); ++i)
	{
		auto ft = static_cast<FileType>(i);
		if (IsFileType(ft, data, size)) {
            // printf("GetFileType: Auto-detected Type %d\n", (int)ft);
			return ft;
        }
	}

    // printf("GetFileType: Unknown Format\n");
	//assert(false); // Disable assert to prevent crash during debug
	return FileType::Unknown;
}

namespace RealSpace2
{
D3DPtr<IDirect3DTexture9> LoadTexture(const void * data, size_t size,
	float sample_ratio,
	TextureInfo& info, const char * ext)
{
    // printf("LoadTexture: Entry. Size=%lu\n", (unsigned long)size);
	auto ft = GetFileType(data, size, ext);
	if (ft == FileType::Unknown) {
        printf("LoadTexture: FileType Unknown. Aborting.\n");
		return nullptr;
    }

	switch (ft)
	{
	case FileType::BMP:
	case FileType::JPG:
	case FileType::PNG:
	case FileType::TGA:
        // printf("LoadTexture: Auto-detected type %d. Delegating to LoadSTB for %s\n", (int)ft, ext ? ext : "null");
		return LoadSTB(data, size, sample_ratio, info);
		break;
	case FileType::DDS:
        // printf("LoadTexture: Auto-detected DDS. Delegating to LoadDDS for %s\n", ext ? ext : "null");
		return LoadDDS(data, size, sample_ratio, info);
		break;
	case FileType::WEBP:
		return LoadWebP(data, size, sample_ratio, info);
		break;
	};

	return nullptr;
}
}