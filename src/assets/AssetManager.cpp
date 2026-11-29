#include "assets/AssetManager.hpp"
#include <cstdio>
#include <filesystem>

namespace gta::assets {

namespace fs = std::filesystem;

void AssetManager::applyParams(Texture2D& tex, const TexParams& p) {
    if (p.mip) {
        GenTextureMipmaps(&tex);
        SetTextureFilter(tex, p.filter == TexFilter::Point ? TEXTURE_FILTER_POINT : TEXTURE_FILTER_TRILINEAR);
    } else {
        SetTextureFilter(tex, p.filter == TexFilter::Point ? TEXTURE_FILTER_POINT : TEXTURE_FILTER_BILINEAR);
    }
    SetTextureWrap(tex, p.wrap == TexWrap::Repeat ? TEXTURE_WRAP_REPEAT : TEXTURE_WRAP_CLAMP);
}

const Texture2D* AssetManager::getTexture(const std::string& path, bool generateMipmaps,
                                          TexFilter filter, TexWrap wrap) {
    if (path.empty()) return nullptr;
    const auto it = textures_.find(path);
    if (it != textures_.end()) {
        return &it->second;
    }
    if (!fs::exists(path)) {
        return nullptr;
    }
    Texture2D tex = LoadTexture(path.c_str());
    if (tex.id == 0) {
        return nullptr;
    }
    const TexParams params{generateMipmaps, filter, wrap};
    applyParams(tex, params);
    textureParams_[path] = params;
    auto [inserted, _] = textures_.emplace(path, tex);
    return &inserted->second;
}

void AssetManager::reloadAllTextures() {
    for (auto& [path, tex] : textures_) {
        if (!fs::exists(path)) continue;
        Texture2D reloaded = LoadTexture(path.c_str());
        if (reloaded.id != 0) {
            UnloadTexture(tex);
            applyParams(reloaded, textureParams_[path]);   // mip / filter / wrap 全部重新套用
            tex = reloaded;
        }
    }
}

bool AssetManager::loadCjkFont(
    const std::string& primaryTtf,
    int baseSize,
    const std::vector<int>& codepoints
) {
    defaultFont_ = GetFontDefault();
    if (hasCustomFont_) {
        UnloadFont(customFont_);
        hasCustomFont_ = false;
        activeFontPath_.clear();
    }

    // ONLY single-font .otf / .ttf files (stb_truetype does NOT support macOS .ttc collections!)
    const std::vector<std::string> candidates = {
        primaryTtf,
        "assets/fonts/NotoSansTC-Bold.otf",
        "assets/fonts/NotoSansTC-Bold.ttf",
        "/System/Library/Fonts/Supplemental/Arial Unicode.ttf",
        "/Library/Fonts/Arial Unicode.ttf",
        "C:/Windows/Fonts/kaiu.ttf",
        "C:/Windows/Fonts/simhei.ttf"
    };

    for (const auto& candidate : candidates) {
        if (candidate.empty() || !fs::exists(candidate)) continue;
        std::vector<int> cpCopy = codepoints;
        Font loaded = LoadFontEx(
            candidate.c_str(),
            baseSize,
            cpCopy.empty() ? nullptr : cpCopy.data(),
            static_cast<int>(cpCopy.size())
        );
        // Actively verify Traditional Chinese glyph '臺' (U+81FA) exists in loaded font!
        const int taiIdx = GetGlyphIndex(loaded, 0x81FA);
        if (loaded.texture.id != 0 && loaded.glyphCount > 0 && taiIdx >= 0 && loaded.glyphs[taiIdx].value == 0x81FA) {
            SetTextureFilter(loaded.texture, TEXTURE_FILTER_BILINEAR);
            customFont_     = loaded;
            hasCustomFont_  = true;
            activeFontPath_ = candidate;
            return true;
        }
        if (loaded.texture.id != 0) {
            UnloadFont(loaded);
        }
    }
    return false;
}

void AssetManager::unloadAll() {
    for (auto& [_, tex] : textures_) {
        if (tex.id != 0) UnloadTexture(tex);
    }
    textures_.clear();
    textureParams_.clear();
    if (hasCustomFont_) {
        UnloadFont(customFont_);
        hasCustomFont_ = false;
    }
}

Color parseHexColor(const std::string& hex, unsigned char alpha) {
    if (hex.size() < 7 || hex[0] != '#') {
        return Color{128, 128, 128, alpha};
    }
    unsigned int r = 128, g = 128, b = 128;
    std::sscanf(hex.c_str() + 1, "%02x%02x%02x", &r, &g, &b);
    return Color{
        static_cast<unsigned char>(r),
        static_cast<unsigned char>(g),
        static_cast<unsigned char>(b),
        alpha
    };
}

} // namespace gta::assets
