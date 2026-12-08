#pragma once
#include <algorithm>
#include <cmath>
#include <vector>
#include "sim/Projection.hpp"   // RoadGeometry / RoadCurveLUT（無 raylib 依賴，gta_tests 已在使用）

namespace gta::render {

struct RectF { float x = 0, y = 0, w = 0, h = 0; };
struct Point2F { float x = 0, y = 0; };

/// 虛擬解析度（預設 1280×720）等比縮放至實體視窗的排版結果（維持長寬比，非 16:9 補黑邊）。
struct ViewportScale {
    float virtualW = 1280.0f;
    float virtualH = 720.0f;
    float scale    = 1.0f;
    RectF dst{0.0f, 0.0f, 1280.0f, 720.0f};
};

inline ViewportScale computeViewportScale(float windowW, float windowH,
                                          float virtualW = 1280.0f, float virtualH = 720.0f) {
    ViewportScale v{};
    v.virtualW = (virtualW > 0.0f) ? virtualW : 1280.0f;
    v.virtualH = (virtualH > 0.0f) ? virtualH : 720.0f;
    if (windowW <= 0.0f || windowH <= 0.0f) {
        v.scale = 1.0f;
        v.dst   = {0.0f, 0.0f, v.virtualW, v.virtualH};
        return v;
    }
    v.scale = std::min(windowW / v.virtualW, windowH / v.virtualH);
    const float dstW = v.virtualW * v.scale;
    const float dstH = v.virtualH * v.scale;
    v.dst = {(windowW - dstW) * 0.5f, (windowH - dstH) * 0.5f, dstW, dstH};
    return v;
}

/// 將實體視窗座標（如 GetMousePosition）反算為虛擬畫布座標，並夾限於 [0, virtualW] × [0, virtualH]。
inline Point2F screenToVirtualPoint(const ViewportScale& v, float screenX, float screenY) {
    const float invScale = (v.scale > 1e-6f) ? (1.0f / v.scale) : 1.0f;
    const float vx = std::clamp((screenX - v.dst.x) * invScale, 0.0f, v.virtualW);
    const float vy = std::clamp((screenY - v.dst.y) * invScale, 0.0f, v.virtualH);
    return Point2F{vx, vy};
}

/// 天空繪製視窗：src 給 DrawTexturePro 的來源矩形，dst 為目標矩形。
/// tiled=true 時 src.x + src.w 可能超過 texW，繪製端需讓該紋理設為 REPEAT，一次繪製即可。
struct SkyWindow {
    RectF src;
    RectF dst;
    bool  tiled = false;   // false = 圖太窄不能捲動，整張貼滿 dst（降級行為）
};

struct BackgroundLayout {
    float viewportW = 1280.0f, viewportH = 720.0f, horizonY = 215.0f;

    /// 唯一建構入口：直接取 RoadGeometry，避免與 Projection.hpp 常數脫鉤（定義在類別之後）。
    static BackgroundLayout from(const sim::RoadGeometry& g);

    RectF skyRect()    const { return {0.0f, 0.0f, viewportW, horizonY}; }
    RectF groundRect() const { return {0.0f, horizonY, viewportW, viewportH - horizonY}; }
    RectF menuRect()   const { return {0.0f, 0.0f, viewportW, viewportH}; }

    /// 關卡卡片預覽矩形。對齊 main.cpp 卡片色塊（r.x+14 / r.y+84 / r.width-28 / 140）。
    /// 真實卡片 r = {56 + i*296, 214, 278, 440} → 第 0 張 thumb = {70, 298, 250, 140}。
    RectF cardThumbRect(RectF card) const {
        return {card.x + 14.0f, card.y + 84.0f,
                std::max(0.0f, card.w - 28.0f), 140.0f};
    }

    /// 天空視差視窗。等比縮放 s = horizonY / texH，畫面寬對應來源寬 srcW = viewportW / s。
    /// scrollRate / parallaxFactor 的單位是「螢幕像素」，除以 s 換成來源像素（水平垂直縮放比一致，不壓扁）。
    /// 紋理寬度 < 1.05 × srcW 視為「不可捲動的整張圖」（如 1280×215）：整張貼滿，不做捲動。
    SkyWindow skyWindow(float texW, float texH, float distanceM, float horizonCurveOffset,
                        float scrollRate, float parallaxFactor) const {
        SkyWindow w;
        w.dst = skyRect();
        w.src = {0.0f, 0.0f, texW, texH};
        if (texW <= 0.0f || texH <= 0.0f) return w;
        const float s    = horizonY / texH;
        const float srcW = viewportW / s;
        if (texW < srcW * 1.05f) return w;                 // 降級：整張貼滿
        float x = std::fmod((distanceM * scrollRate + horizonCurveOffset * parallaxFactor) / s, texW);
        if (x < 0.0f) x += texW;
        w.src = {x, 0.0f, srcW, texH};
        w.tiled = true;
        return w;
    }
};

inline BackgroundLayout BackgroundLayout::from(const sim::RoadGeometry& g) {
    BackgroundLayout L;
    L.viewportW = g.viewportW; L.viewportH = g.viewportH; L.horizonY = g.horizonY;
    return L;
}

/// 選關卡片 thumb 內部版型（沿用舊 PNG thumb 的比例）：
/// 地平線在 thumb 高度的 54% 處；路面三角由地平線中央向下展開，底邊半寬 = thumb 寬 × 0.38。
inline constexpr float kCardThumbHorizon      = 0.54f;
inline constexpr float kCardThumbRoadHalfBase = 0.38f;

/// 天空色帶幾何：輸入各段「頂端 y 比例」（0..1），輸出相對應的像素 y 區間。
/// 最後一段延伸到 skyH；y 非遞增時該段壓成零高度（不會產生反向矩形）。
/// 空輸入或 skyH <= 0 回傳空 vector，呼叫端退回兩色漸層。
struct SkyBandRect {
    float y0 = 0.0f, y1 = 0.0f;
};

inline std::vector<SkyBandRect> skyBandRects(const std::vector<float>& tops, float skyH) {
    std::vector<SkyBandRect> out;
    if (tops.empty() || skyH <= 0.0f) return out;
    out.reserve(tops.size());
    for (size_t i = 0; i < tops.size(); ++i) {
        SkyBandRect r;
        r.y0 = std::clamp(tops[i], 0.0f, 1.0f) * skyH;
        const float nextT = (i + 1 < tops.size()) ? tops[i + 1] : 1.0f;
        r.y1 = std::clamp(nextT, 0.0f, 1.0f) * skyH;
        if (r.y1 < r.y0) r.y1 = r.y0;   // 非遞增 → 零高度
        out.push_back(r);
    }
    return out;
}

/// 遠景剪影幾何（純函式、無 raylib / 無 config 型別依賴，可單測）。
///
/// 一層遠景被視為「高度函數」：上緣由 (x, h) 點序列描述，
///   x = tile 內正規化位置（0..1），h = 層內高度（0..1）。
/// 輸出為螢幕像素的上緣折線（x 遞增），底邊由呼叫端補在地平線上。
/// 空輸入、長度不符、tileW 或 heightBudget <= 0 時回傳空 vector。
struct SkylineTopPoint {
    float x = 0.0f, y = 0.0f;
};

inline std::vector<SkylineTopPoint> skylineTopEdge(const std::vector<float>& xs,
                                                   const std::vector<float>& hs,
                                                   float tileW, float horizonY,
                                                   float heightBudget, float xOffsetPx) {
    std::vector<SkylineTopPoint> out;
    if (xs.size() != hs.size() || xs.size() < 2) return out;
    if (tileW <= 0.0f || heightBudget <= 0.0f) return out;
    out.reserve(xs.size());
    for (size_t i = 0; i < xs.size(); ++i) {
        const float x = std::clamp(xs[i], 0.0f, 1.0f);
        const float h = std::clamp(hs[i], 0.0f, 1.0f);
        out.push_back(SkylineTopPoint{xOffsetPx + x * tileW, horizonY - h * heightBudget});
    }
    return out;
}

/// 把上緣折線填色成「直立梯形欄」的三角形清單（每段 2 個三角形），底邊在 baseY，
/// 並水平裁切到 [clipX0, clipX1]（裁切處以線性內插求上緣 y）。
///
/// 為什麼不用「以左下角為中心的扇形」：扇形只對「從左下角看得到整個輪廓」的形狀成立，
/// 只要有往右上爬的線段（建築側邊、山的上坡），三角形就會蓋到輪廓上方，
/// 矩形建築會變成斜坡。逐欄填色對任何高度函數都正確，且互不重疊。
///
/// 頂點順序與 drawOutRunRoadLUT 的 drawTrap 相同（左上 → 左下 → 右下 / 左上 → 右下 → 右上），
/// raylib 的 DrawTriangle 要求這個繞向，否則會被背面剔除。
/// 寬度為 0 的段（建築的垂直邊）不產生三角形：相鄰兩欄已蓋滿。
struct SkylineTriangle {
    SkylineTopPoint a, b, c;
};

inline std::vector<SkylineTriangle> skylineFillTriangles(const std::vector<SkylineTopPoint>& top,
                                                         float baseY, float clipX0, float clipX1) {
    std::vector<SkylineTriangle> out;
    if (top.size() < 2 || clipX1 <= clipX0) return out;
    out.reserve((top.size() - 1) * 2);
    for (size_t i = 0; i + 1 < top.size(); ++i) {
        SkylineTopPoint p0 = top[i], p1 = top[i + 1];
        if (p1.x <= p0.x) continue;                       // 垂直邊 / 非遞增：無寬度
        if (p1.x <= clipX0 || p0.x >= clipX1) continue;   // 完全在裁切範圍外
        const float slope = (p1.y - p0.y) / (p1.x - p0.x);
        if (p0.x < clipX0) { p0.y += slope * (clipX0 - p0.x); p0.x = clipX0; }
        if (p1.x > clipX1) { p1.y = p0.y + slope * (clipX1 - p0.x); p1.x = clipX1; }
        const SkylineTopPoint bl{p0.x, baseY}, br{p1.x, baseY};
        out.push_back({p0, bl, br});
        out.push_back({p0, br, p1});
    }
    return out;
}

/// 要畫哪幾片 tile 才能蓋滿 [0, viewW]。回傳每片 tile 左緣的螢幕 x。
/// scrollPx 隨距離增加 → tile 向左移（符合「車往前開、遠景往後退」）。
/// 起點為 -fmod(scrollPx, tileW)，因此接縫處連續；多畫一片避免右側露白。
inline std::vector<float> skylineTileOffsets(float scrollPx, float tileW, float viewW) {
    std::vector<float> out;
    if (tileW <= 0.0f || viewW <= 0.0f) return out;
    float off = std::fmod(scrollPx, tileW);
    if (off < 0.0f) off += tileW;
    const int count = static_cast<int>(std::floor(viewW / tileW)) + 2;
    out.reserve(count);
    for (int k = 0; k < count; ++k) out.push_back(-off + k * tileW);
    return out;
}

/// 單一道路條帶（梯形）的幾何；算式一字不差搬自 drawOutRunRoadLUT 原本的條帶迴圈。
struct RoadStripGeom {
    float yTop, yBot, cxTop, cxBot, rwTop, rwBot;
};

inline RoadStripGeom roadStrip(const sim::RoadGeometry& g, const sim::RoadCurveLUT& lut,
                               int strip, int strips) {
    const float p0 = static_cast<float>(strip)     / static_cast<float>(strips);
    const float p1 = static_cast<float>(strip + 1) / static_cast<float>(strips);
    RoadStripGeom r{};
    r.yTop  = g.horizonY + p0 * (g.viewportH - g.horizonY);
    r.yBot  = g.horizonY + p1 * (g.viewportH - g.horizonY) + 1.0f;   // +1.0f 防縫隙
    r.rwTop = g.roadFarW + p0 * (g.roadNearW - g.roadFarW);
    r.rwBot = g.roadFarW + p1 * (g.roadNearW - g.roadFarW);
    r.cxTop = g.viewportW * 0.5f + lut.offsetAtP(p0);
    r.cxBot = g.viewportW * 0.5f + lut.offsetAtP(p1);
    return r;
}
// 柏油半寬 = rw*0.50、路緣外緣半寬 = rw*0.54、車道線 = rw*0.25，維持在 drawOutRunRoadLUT 內用 rwTop/rwBot 計算。
// 注意：manualCurveBias 是加在「曲率」上（Projection.hpp），已包含在 lut 內，不要再加到 cx。

} // namespace gta::render
