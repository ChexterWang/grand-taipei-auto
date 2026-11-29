// 障礙物生成密度模擬（獨立小程式，不依賴 raylib / 專案其他程式碼）
//
// 重現 src/main.cpp 的「依時間生成 + 依相對速度前進」模型，量測「玩家速度」對路面障礙物密度的影響。
//   * 生成：spawnTimer 每 stage.spawnIntervalSec * U(0.72, 1.20) 秒生成一個（main.cpp 的 Obstacles & Powerups Spawner）
//   * 種類/出生 z/自身前進速度 speedZ：與 main.cpp 完全相同（見下方 kinds 表）
//   * 前進：zRel -= max(0, deltaDist - speedZ * dt)（MovementAI.hpp stepObstacleMotion / main.cpp 的 powerup 分支）
//   * 玩家：固定速度 v km/h，世界速度 = v / 3.6 * 1.45 m/s（CarPhysics.hpp）
//   * 回收：zRel < -2 才移除（main.cpp: if (tr.zRel < -2.0f) toDestroy...）
//
// 編譯：g++ -O2 -std=c++17 -o spawn_density_sim tools/spawn_density_sim.cpp
// 執行：./spawn_density_sim            （預設 stage_1 參數；可傳入 interval 秒數，例如 ./spawn_density_sim 0.65）
#include <algorithm>
#include <cstdio>
#include <cmath>
#include <cstdlib>
#include <random>
#include <vector>

struct Obj { float z; float speedZ; int lane; bool hard; };

struct Kind { float spawnZ; float speedZ; bool hard; };

static Kind pickKind(std::mt19937& rng) {
    std::uniform_int_distribution<int> d99(0, 99), d3(0, 3), d1(0, 1);
    const int roll = d99(rng);
    if (roll < 18) return {58.0f, 0.0f, false};                       // powerup（靜止）
    if (roll < 64) {                                                  // soft：bike / jaywalker / cat / magpie
        switch (d3(rng)) {
            case 0:  return {60.0f, 5.5f, false};                     // ntu_bike
            case 1:  return {60.0f, 0.0f, false};                     // jaywalker
            case 2:  return {60.0f, 0.0f, false};                     // cat
            default: return {60.0f, 3.0f, false};                     // magpie
        }
    }
    return d1(rng) ? Kind{62.0f, 9.0f, true} : Kind{62.0f, 0.0f, true}; // hard：bus / truck
}

struct Result {
    double avgAlive, maxAlive;        // 路面（0, 62] 內同時存在的物件數
    double avgNear, maxNear;          // 近端 (0, 30] m 內物件數
    double wallFrac;                  // 任一 6 m 帶內 4 條車道同時被佔滿的時間比例（無處可躲）
    double minSpawnGapM;              // 連續兩次生成之間的世界距離（公尺）平均值
    int    totalSpawned;
    int    stuckFar;                  // 結束時仍卡在 z > 55 m、尚未接近玩家的物件數
};

// 模式 0 = 現況；1 = 生成時鐘依車速縮放（spawnTimer -= dt * clamp(v/ref, 0, 1)，低於 minKmh 不生成）；
// 模式 2 = 模式 1 + 出生點淨空 + 近場數量上限 + 禁止 4 線全滿。參數為提案預設值。
struct Policy { int mode = 0; bool recede = false; float refKmh = 40.0f; float minKmh = 3.0f; float clearanceM = 6.0f; int maxAhead = 10; };

static Result run(float vKmh, float interval, float seconds, unsigned seed, const Policy& pol) {
    std::mt19937 rng(seed);
    std::uniform_real_distribution<float> u(0.72f, 1.20f);
    std::uniform_int_distribution<int> lane(0, 3);
    const float dt = 1.0f / 60.0f;
    const float w = vKmh / 3.6f * 1.45f;     // 世界速度 m/s
    const float dd = w * dt;                 // deltaDist
    std::vector<Obj> objs;
    float timer = 1.2f;
    double sumAlive = 0, sumNear = 0, maxAlive = 0, maxNear = 0, wallT = 0, tot = 0;
    int spawned = 0;
    for (float t = 0; t < seconds; t += dt) {
        float clockRate = 1.0f;
        if (pol.mode >= 1) clockRate = (vKmh < pol.minKmh) ? 0.0f : std::min(1.0f, vKmh / pol.refKmh);
        timer -= dt * clockRate;
        if (timer <= 0.0f) {
            timer = interval * u(rng);
            const Kind k = pickKind(rng);
            int ln = lane(rng);
            bool allow = true;
            if (pol.mode == 2 || pol.mode == 4) {
                int ahead = 0; bool occ[4] = {false, false, false, false};
                for (const auto& o : objs) {
                    if (o.z > 0.0f && o.z <= 62.0f) ++ahead;
                    if (std::fabs(o.z - k.spawnZ) < pol.clearanceM) allow = false;     // 出生點淨空
                    if (std::fabs(o.z - k.spawnZ) < 6.0f) occ[o.lane] = true;
                }
                if (ahead >= pol.maxAhead) allow = false;                              // 近場數量上限
                if (occ[ln]) { for (int i = 0; i < 4; ++i) if (!occ[i]) { ln = i; break; } }
                int n = 0; for (int i = 0; i < 4; ++i) n += occ[i];
                if (n >= 3) allow = false;                                             // 不讓 4 線全滿
            }
            if (!allow) {
                timer = 0.25f;                                                       // 被擋下：稍後重試
            } else {
                objs.push_back({k.spawnZ, k.speedZ, ln, k.hard});
                ++spawned;
            }
        }
        for (auto& o : objs) {
            const float rel = dd - o.speedZ * dt;
            o.z -= (pol.recede ? rel : std::max(0.0f, rel));                    // E：比玩家快的車流向前駛離（可為負）
        }
        objs.erase(std::remove_if(objs.begin(), objs.end(), [](const Obj& o) { return o.z < -2.0f || o.z > 70.0f; }), objs.end());

        int alive = 0, nearCnt = 0;
        for (const auto& o : objs) { if (o.z > 0.0f && o.z <= 62.0f) ++alive; if (o.z > 0.0f && o.z <= 30.0f) ++nearCnt; }
        sumAlive += alive; sumNear += nearCnt; maxAlive = std::max<double>(maxAlive, alive); maxNear = std::max<double>(maxNear, nearCnt);
        // 6 m 帶內是否 4 線全滿：只在 z∈(0,30] 以 1 m 步進掃描
        bool wall = false;
        for (float z0 = 0.0f; z0 <= 30.0f && !wall; z0 += 1.0f) {
            bool occ[4] = {false, false, false, false};
            for (const auto& o : objs) if (o.z >= z0 && o.z < z0 + 6.0f) occ[o.lane] = true;
            wall = occ[0] && occ[1] && occ[2] && occ[3];
        }
        if (wall) wallT += 1.0;
        tot += 1.0;
    }
    int stuck = 0;
    for (const auto& o : objs) if (o.z > 55.0f) ++stuck;
    Result r{};
    r.avgAlive = sumAlive / tot; r.maxAlive = maxAlive; r.avgNear = sumNear / tot; r.maxNear = maxNear;
    r.wallFrac = wallT / tot; r.totalSpawned = spawned; r.stuckFar = stuck;
    r.minSpawnGapM = (spawned > 0) ? (double)w * seconds / spawned : 0.0;
    return r;
}

int main(int argc, char** argv) {
    const float interval = (argc > 1) ? (float)std::atof(argv[1]) : 1.25f;   // stage_1 = 1.25
    const int onlyMode   = (argc > 2) ? std::atoi(argv[2]) : -1;             // -1 = 三種模式都跑
    const float seconds = 60.0f;
    const char* names[] = {"現況（依時間生成）", "提案 A：生成時鐘依車速縮放", "提案 A+B：A + 出生點淨空/數量上限/不封 4 線", "提案 A+E：A + 比玩家快的車流駛離並回收", "提案 A+B+E（建議組合）"};
    std::printf("spawn_interval_sec = %.2f，模擬 %.0f 秒，各速度取 20 個亂數種子平均\n", interval, seconds);
    const float speeds[] = {2, 5, 8, 10, 15, 20, 30, 42, 60, 90};
    for (int mode = 0; mode <= 4; ++mode) {
        if (onlyMode >= 0 && mode != onlyMode) continue;
        Policy pol; pol.mode = mode; pol.recede = (mode == 3 || mode == 4);
        std::printf("\n== %s ==\n", names[mode]);
        std::printf("%-6s %-8s %-9s %-10s %-10s %-9s %-9s %-8s\n",
                    "km/h", "世界m/s", "平均間距m", "路面平均數", "路面最大數", "近端平均", "近端最大", "4線牆%");
        for (float v : speeds) {
            Result acc{};
            const int N = 20;
            for (int s = 0; s < N; ++s) {
                const Result r = run(v, interval, seconds, 1000u + (unsigned)s, pol);
                acc.avgAlive += r.avgAlive; acc.maxAlive = std::max(acc.maxAlive, r.maxAlive);
                acc.avgNear += r.avgNear;   acc.maxNear = std::max(acc.maxNear, r.maxNear);
                acc.wallFrac += r.wallFrac; acc.totalSpawned += r.totalSpawned;
            }
            const double w = v / 3.6 * 1.45;
            const double gap = acc.totalSpawned > 0 ? w * seconds / (acc.totalSpawned / (double)N) : 0.0;
            std::printf("%-6.0f %-8.1f %-9.1f %-10.1f %-10.0f %-9.1f %-9.0f %-8.1f\n",
                        v, w, gap, acc.avgAlive / N, acc.maxAlive, acc.avgNear / N, acc.maxNear, 100.0 * acc.wallFrac / N);
        }
    }
    return 0;
}
