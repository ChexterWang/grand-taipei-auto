#pragma once
#include <cstdint>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace gta::core {

/// Collects deduplicated Unicode codepoints from UTF-8 strings (e.g. game_config.json
/// + UI labels) so Raylib's LoadFontEx only rasterizes glyphs actually needed,
/// keeping Traditional Chinese rendering crisp without wasting hundreds of MB of VRAM.
class Utf8CodepointCollector {
public:
    Utf8CodepointCollector() {
        // Always include printable ASCII (0x20..0x7E)
        for (int cp = 0x20; cp <= 0x7E; ++cp) {
            codepoints_.insert(cp);
        }
    }

    void addUtf8(std::string_view text) {
        size_t i = 0;
        const size_t n = text.size();
        while (i < n) {
            const auto b0 = static_cast<uint8_t>(text[i]);
            int cp = 0;
            size_t len = 1;
            if ((b0 & 0x80) == 0) {
                cp = b0;
                len = 1;
            } else if ((b0 & 0xE0) == 0xC0 && i + 1 < n) {
                cp = ((b0 & 0x1F) << 6) | (static_cast<uint8_t>(text[i + 1]) & 0x3F);
                len = 2;
            } else if ((b0 & 0xF0) == 0xE0 && i + 2 < n) {
                cp = ((b0 & 0x0F) << 12) |
                     ((static_cast<uint8_t>(text[i + 1]) & 0x3F) << 6) |
                     (static_cast<uint8_t>(text[i + 2]) & 0x3F);
                len = 3;
            } else if ((b0 & 0xF8) == 0xF0 && i + 3 < n) {
                cp = ((b0 & 0x07) << 18) |
                     ((static_cast<uint8_t>(text[i + 1]) & 0x3F) << 12) |
                     ((static_cast<uint8_t>(text[i + 2]) & 0x3F) << 6) |
                     (static_cast<uint8_t>(text[i + 3]) & 0x3F);
                len = 4;
            } else {
                // Skip invalid continuation byte safely
                ++i;
                continue;
            }
            if (cp >= 0x20) {
                codepoints_.insert(cp);
            }
            i += len;
        }
    }

    std::vector<int> toVector() const {
        return std::vector<int>(codepoints_.begin(), codepoints_.end());
    }

    size_t count() const { return codepoints_.size(); }

private:
    std::set<int> codepoints_;
};

} // namespace gta::core
