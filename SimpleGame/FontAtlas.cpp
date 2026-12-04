#include "stdafx.h"
#include "FontAtlas.h"
#include "RenderDiagnostics.h"
#include <algorithm>
#include <array>
#include <cstring>
#include <chrono>
#include <vector>

FontAtlas::~FontAtlas()
{
    if (dc)
    {
        if (previousFont && previousFont != HGDI_ERROR)
        {
            SelectObject(dc, previousFont);
        }
        if (previousBitmap && previousBitmap != HGDI_ERROR)
        {
            SelectObject(dc, previousBitmap);
        }
        DeleteDC(dc);
    }
    if (font)
    {
        DeleteObject(font);
    }
    if (bitmap)
    {
        DeleteObject(bitmap);
    }
    if (texture)
    {
        glDeleteTextures(1, &texture);
    }
}

bool FontAtlas::Initialize()
{
    dc = CreateCompatibleDC(nullptr);
    font = CreateFontW(-16, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, HANGEUL_CHARSET,
                       OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY,
                       DEFAULT_PITCH | FF_DONTCARE, L"Malgun Gothic");
    if (!dc || !font)
    {
        return false;
    }
    previousFont = SelectObject(dc, font);
    TEXTMETRICW metrics = {};
    WORD koreanGlyph = 0xffff;
    if (!previousFont || previousFont == HGDI_ERROR || !GetTextMetricsW(dc, &metrics) ||
        GetGlyphIndicesW(dc, L"한", 1, &koreanGlyph, GGI_MARK_NONEXISTING_GLYPHS) == GDI_ERROR ||
        koreanGlyph == 0xffff || metrics.tmHeight > CellSize - Padding * 2)
    {
        return false;
    }
    ascent = metrics.tmAscent;
    BITMAPINFO info = {};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = CellSize;
    info.bmiHeader.biHeight = -CellSize; // Top-down rows match screen-space UVs.
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &pixels, nullptr, 0);
    if (!bitmap || !pixels)
    {
        return false;
    }
    previousBitmap = SelectObject(dc, bitmap);
    if (!previousBitmap || previousBitmap == HGDI_ERROR)
    {
        return false;
    }
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(255, 255, 255));
    SetTextAlign(dc, TA_LEFT | TA_TOP | TA_NOUPDATECP);

    glGenTextures(1, &texture);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    atlasPixels.assign(TextureSize * TextureSize, 0);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, TextureSize, TextureSize, 0, GL_RED, GL_UNSIGNED_BYTE,
                 atlasPixels.data());
    GLint allocatedWidth = 0;
    glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &allocatedWidth);
    if (allocatedWidth != TextureSize)
    {
        return false;
    }
    fallback = Get(L'?');
    FlushUploads();
    RenderDiagnostics::Get().Event(
        "font=Malgun_Gothic height=16 atlas=2048x2048_R8 cells=4096 glyphs_cached_on_first_use");
    return fallback.visible;
}

const FontAtlas::Glyph& FontAtlas::Get(wchar_t character)
{
    const auto found = glyphs.find(character);
    if (found != glyphs.end())
    {
        return found->second;
    }

    struct RasterTimer
    {
        double& total;
        std::chrono::steady_clock::time_point start;

        ~RasterTimer()
        {
            total +=
                std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start)
                    .count();
        }
    } timer{rasterMilliseconds, std::chrono::steady_clock::now()};

    constexpr int columns = TextureSize / CellSize;
    if (glyphs.size() >= columns * columns)
    {
        if (!capacityReported)
        {
            RenderDiagnostics::Get().Event("font_atlas_full: unsupported new glyphs use '?' ");
            capacityReported = true;
        }
        return fallback;
    }
    WORD glyphIndex = 0xffff;
    SIZE extent = {};
    if (GetGlyphIndicesW(dc, &character, 1, &glyphIndex, GGI_MARK_NONEXISTING_GLYPHS) ==
            GDI_ERROR ||
        glyphIndex == 0xffff || !GetTextExtentPoint32W(dc, &character, 1, &extent) ||
        extent.cx > CellSize - Padding * 2)
    {
        return glyphs.emplace(character, fallback).first->second;
    }

    std::memset(pixels, 0, CellSize * CellSize * 4);
    if (!TextOutW(dc, Padding, Padding, &character, 1) || !GdiFlush())
    {
        return glyphs.emplace(character, fallback).first->second;
    }
    std::array<unsigned char, CellSize * CellSize> alpha = {};
    const auto* source = static_cast<const unsigned char*>(pixels);
    bool visible = false;
    for (std::size_t i = 0; i < alpha.size(); ++i)
    {
        alpha[i] = (std::max)(source[i * 4], (std::max)(source[i * 4 + 1], source[i * 4 + 2]));
        visible = visible || alpha[i] != 0;
    }
    const int slot = static_cast<int>(glyphs.size());
    const int x = (slot % columns) * CellSize, y = (slot / columns) * CellSize;
    if (visible)
    {
        for (int row = 0; row < CellSize; ++row)
        {
            std::copy_n(alpha.data() + row * CellSize, CellSize,
                        atlasPixels.data() + (y + row) * TextureSize + x);
        }
        dirtyFirstSlot = (std::min)(dirtyFirstSlot, slot);
        dirtyLastSlot = (std::max)(dirtyLastSlot, slot);
    }
    const Glyph result{static_cast<float>(x) / TextureSize, static_cast<float>(y) / TextureSize,
                       static_cast<float>(extent.cx), visible};
    return glyphs.emplace(character, result).first->second;
}

void FontAtlas::FlushUploads()
{
    if (dirtyLastSlot < dirtyFirstSlot)
    {
        return;
    }
    const auto start = std::chrono::steady_clock::now();
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, texture);
    constexpr int columns = TextureSize / CellSize;
    // Slots are append-only: upload the first partial row, full rows, and last partial row.
    // This avoids a wide bounding rectangle when two new glyphs straddle a row boundary.
    int slot = dirtyFirstSlot;
    while (slot <= dirtyLastSlot)
    {
        const int column = slot % columns;
        const int remaining = dirtyLastSlot - slot + 1;
        const int cells = (std::min)(columns - column, remaining);
        const int rows = column == 0 && cells == columns ? remaining / columns : 1;
        const int x = column * CellSize, y = (slot / columns) * CellSize;
        const int width = cells * CellSize, height = rows * CellSize;
        const auto* source = atlasPixels.data() + y * TextureSize + x;
        if (width != TextureSize)
        {
            uploadPixels.resize(static_cast<std::size_t>(width) * height);
            for (int row = 0; row < height; ++row)
            {
                std::copy_n(source + row * TextureSize, width, uploadPixels.data() + row * width);
            }
            source = uploadPixels.data();
        }
        // Complete 32-pixel cells preserve the existing unpack alignment.
        glTexSubImage2D(GL_TEXTURE_2D, 0, x, y, width, height, GL_RED, GL_UNSIGNED_BYTE, source);
        uploadedBytes += static_cast<std::size_t>(width) * height;
        ++uploadCalls;
        slot += cells * rows;
    }
    dirtyFirstSlot = columns * columns;
    dirtyLastSlot = -1;
    uploadMilliseconds +=
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
}

std::wstring FontAtlas::Decode(const char* text)
{
    if (!text || !*text)
    {
        return {};
    }
    const int size = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text, -1, nullptr, 0);
    if (size <= 0)
    {
        return L"?";
    }
    std::wstring decoded(static_cast<std::size_t>(size), L'\0');
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text, -1, &decoded[0], size);
    decoded.pop_back();
    // The current UI uses BMP glyphs. Replace an unsupported supplementary character once.
    std::wstring result;
    for (std::size_t i = 0; i < decoded.size(); ++i)
    {
        const wchar_t ch = decoded[i];
        if (ch >= 0xd800 && ch <= 0xdbff)
        {
            ++i;
            result.push_back(L'?');
        }
        else
        {
            result.push_back(ch < L' ' ? L' ' : ch);
        }
    }
    return result;
}

float FontAtlas::Width(const std::wstring& text)
{
    float width = 0;
    for (const wchar_t character : text)
    {
        width += Get(character).advance;
    }
    return width;
}

const FontAtlas::TextLayout& FontAtlas::Layout(const char* text)
{
    const std::string key = text ? text : "";
    if (const auto* cached = layouts.Find(key))
    {
        return *cached;
    }
    TextLayout layout;
    layout.characters = Decode(key.c_str());
    layout.glyphs.reserve(layout.characters.size());
    for (const auto character : layout.characters)
    {
        const auto glyph = Get(character);
        layout.glyphs.push_back({glyph, layout.width});
        layout.width += glyph.advance;
    }
    const auto bytes = key.size() * 2 + layout.characters.capacity() * sizeof(wchar_t) +
                       layout.glyphs.capacity() * sizeof(PlacedGlyph);
    return layouts.Store(key, std::move(layout), bytes);
}

std::string FontAtlas::Fit(const std::string& text, float available)
{
    if (!(available > 0))
    {
        return {};
    }
    const auto key = std::make_pair(text, available);
    if (const auto* cached = fitted.Find(key))
    {
        return *cached;
    }
    const auto& layout = Layout(text.c_str());
    auto decoded = layout.characters;
    if (layout.width > available)
    {
        const float suffixWidth = Get(L'…').advance;
        if (suffixWidth > available)
        {
            return {};
        }
        float width = 0;
        std::size_t count = 0;
        while (count < layout.glyphs.size() &&
               width + layout.glyphs[count].glyph.advance + suffixWidth <= available)
        {
            width += layout.glyphs[count++].glyph.advance;
        }
        decoded.resize(count);
        decoded.push_back(L'…');
    }
    if (decoded.empty())
    {
        return {};
    }
    const int count = static_cast<int>(decoded.size());
    const int size =
        WideCharToMultiByte(CP_UTF8, 0, decoded.data(), count, nullptr, 0, nullptr, nullptr);
    std::string result(static_cast<std::size_t>(size), '\0');
    if (size > 0)
    {
        WideCharToMultiByte(CP_UTF8, 0, decoded.data(), count, &result[0], size, nullptr, nullptr);
    }
    const auto bytes = text.size() * 2 + result.capacity();
    return fitted.Store(key, std::move(result), bytes);
}
