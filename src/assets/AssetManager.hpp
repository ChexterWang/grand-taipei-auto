#pragma once
#include <raylib.h>
#include <string>
#include <unordered_map>
#include <vector>

namespace gta::assets {

enum class TexFilter { Bilinear, Point };
enum class TexWrap   { Clamp, Repeat };

/// RAII cache for Raylib Texture2D & dynamic CJK Font with graceful fallback.
class AssetManager {
public:
    AssetManager() = default;
    ~AssetManager() { unloadAll(); }

    AssetManager(const AssetManager&) = delete;
    AssetManager& operator=(const AssetManager&) = delete;

    /// Load a PNG texture (cached by path; the FIRST call's mip/filter/wrap parameters are the final ones,
    /// so always request the same path with the same parameters). Returns nullptr if file is missing.
    const Texture2D* getTexture(const std::string& path, bool generateMipmaps = false,
                                TexFilter filter = TexFilter::Bilinear, TexWrap wrap = TexWrap::Clamp);

    /// Reload all currently cached textures from disk (for live art iteration).
    void reloadAllTextures();

    /// Load Traditional Chinese TTF using deduplicated Unicode codepoints.
    /// Automatically falls back to OS CJK system fonts if primaryTtf is absent.
    bool loadCjkFont(const std::string& primaryTtf, int baseSize, const std::vector<int>& codepoints);

    const Font& uiFont() const { return hasCustomFont_ ? customFont_ : defaultFont_; }
    const std::string& activeFontPath() const { return activeFontPath_; }
    bool hasCustomFont() const { return hasCustomFont_; }
    size_t loadedTextureCount() const { return textures_.size(); }

    void unloadAll();

private:
    std::unordered_map<std::string, Texture2D> textures_;
    struct TexParams { bool mip = false; TexFilter filter = TexFilter::Bilinear; TexWrap wrap = TexWrap::Clamp; };
    static void applyParams(Texture2D& tex, const TexParams& p);
    std::unordered_map<std::string, TexParams> textureParams_;
    Font customFont_{};
    Font defaultFont_{};
    bool hasCustomFont_ = false;
    std::string activeFontPath_;
};

/// Utility to parse "#RRGGBB" hex strings from game_config.json into Raylib Color.
Color parseHexColor(const std::string& hex, unsigned char alpha = 255);

} // namespace gta::assets
