#pragma once

#include "BoundedCache.h"
#include <GL/glew.h>
#include <Windows.h>
#include <cstddef>
#include <string>
#include <unordered_map>
#include <vector>

// UTF-8 UI text, rasterized once per glyph with the Windows Korean system font.
// The fixed atlas retains its cells for the lifetime of the renderer.
class FontAtlas
{
public:

    static constexpr int CellSize = 32;
    static constexpr int TextureSize = 2048;
    static constexpr int Padding = 2;

    struct Glyph
    {
        float u = 0, v = 0, advance = 0;
        bool visible = false;
    };

    struct PlacedGlyph
    {
        Glyph glyph;
        float x;
    };

    struct TextLayout
    {
        std::wstring characters;
        std::vector<PlacedGlyph> glyphs;
        float width = 0;
    };

    FontAtlas() = default;
    ~FontAtlas();
    FontAtlas(const FontAtlas&) = delete;
    FontAtlas& operator=(const FontAtlas&) = delete;

    bool Initialize();
    const Glyph& Get(wchar_t character);
    void FlushUploads();
    const TextLayout& Layout(const char* text);
    float Width(const std::wstring& text);
    std::string Fit(const std::string& text, float available);
    static std::wstring Decode(const char* text);

    GLuint Texture() const
    {
        return texture;
    }

    int Ascent() const
    {
        return ascent;
    }

    std::size_t UploadedBytes() const
    {
        return uploadedBytes;
    }

    double RasterMilliseconds() const
    {
        return rasterMilliseconds;
    }

    double UploadMilliseconds() const
    {
        return uploadMilliseconds;
    }

    std::size_t UploadCalls() const
    {
        return uploadCalls;
    }

private:

    HDC dc = nullptr;
    HFONT font = nullptr;
    HBITMAP bitmap = nullptr;
    HGDIOBJ previousFont = nullptr, previousBitmap = nullptr;
    void* pixels = nullptr;
    GLuint texture = 0;
    int ascent = 0;
    std::size_t uploadedBytes = 0;
    double rasterMilliseconds = 0, uploadMilliseconds = 0;
    std::size_t uploadCalls = 0;
    std::vector<unsigned char> atlasPixels, uploadPixels;
    int dirtyFirstSlot = (TextureSize / CellSize) * (TextureSize / CellSize), dirtyLastSlot = -1;
    bool capacityReported = false;
    std::unordered_map<wchar_t, Glyph> glyphs;
    BoundedCache<std::string, TextLayout> layouts{256, 2 * 1024 * 1024};
    BoundedCache<std::pair<std::string, float>, std::string> fitted{256, 256 * 1024};
    Glyph fallback;
};
