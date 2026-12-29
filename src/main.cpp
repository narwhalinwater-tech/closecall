#include <Geode/Geode.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <algorithm>
#include <climits>
#include <cstdlib>
#include <vector>

using namespace geode::prelude;

// GD 2.2 physics runs at 240 ticks per second
constexpr int TPS = 240;

struct Input {
    int tick;
    int button;
    bool down;
    bool p1;
};

static std::vector<Input> s_run;   // inputs in this attempt
static std::vector<Input> s_best;  // inputs in the furthest attempt
static int s_bestTick = 0;         // where that attempt ended
static bool s_dead = false;

static bool sameKind(Input const& a, Input const& b) {
    return a.down == b.down && a.button == b.button && a.p1 == b.p1;
}

static void checkDeath(int deathTick) {
    int fps = Mod::get()->getSettingValue<int64_t>("fps");
    int maxFrames = Mod::get()->getSettingValue<int64_t>("max-frames");
    float perFrame = static_cast<float>(TPS) / fps;
    int window = static_cast<int>(maxFrames * perFrame);

    // only compare if the best attempt clearly got past this spot
    if (s_bestTick <= deathTick + window) return;

    // late: the best run pressed just before here and you didn't
    for (auto it = s_best.rbegin(); it != s_best.rend(); ++it) {
        if (!it->down || it->tick > deathTick) continue;
        if (deathTick - it->tick >= window) break;

        bool pressed = std::any_of(s_run.begin(), s_run.end(), [&](Input const& in) {
            return sameKind(in, *it) && std::abs(in.tick - it->tick) < window;
        });
        if (!pressed) {
            float frames = std::max(1, deathTick - it->tick) / perFrame;
            Notification::create(
                fmt::format("Too late! At least {:.1f} frames", frames),
                NotificationIcon::Warning, 1.5f
            )->show();
            return;
        }
        break;
    }

    // early or late: compare your most recent inputs with the best run
    for (auto it = s_run.rbegin(); it != s_run.rend(); ++it) {
        if (deathTick - it->tick > TPS / 2) break;

        int diff = INT_MAX;
        for (auto const& ref : s_best) {
            if (sameKind(ref, *it) && std::abs(it->tick - ref.tick) < std::abs(diff)) {
                diff = it->tick - ref.tick;
            }
        }
        if (diff == 0 || diff == INT_MAX || std::abs(diff) >= window) continue;

        Notification::create(
            fmt::format("{} {:.1f} frames {}",
                it->down ? "Click" : "Release",
                std::abs(diff) / perFrame,
                diff < 0 ? "early" : "late"),
            NotificationIcon::Info, 1.5f
        )->show();
        return;
    }
}

class $modify(GJBaseGameLayer) {
    void handleButton(bool down, int button, bool isPlayer1) {
        if (!s_dead && static_cast<GJBaseGameLayer*>(PlayLayer::get()) == this) {
            s_run.push_back({ static_cast<int>(m_gameState.m_currentProgress), button, down, isPlayer1 });
        }
        GJBaseGameLayer::handleButton(down, button, isPlayer1);
    }
};

class $modify(PlayLayer) {
    bool init(GJGameLevel* level, bool useReplay, bool dontCreateObjects) {
        s_run.clear();
        s_best.clear();
        s_bestTick = 0;
        s_dead = false;
        return PlayLayer::init(level, useReplay, dontCreateObjects);
    }

    void resetLevel() {
        PlayLayer::resetLevel();
        s_dead = false;
        // keeps inputs from before a practice checkpoint
        int now = static_cast<int>(m_gameState.m_currentProgress);
        std::erase_if(s_run, [now](Input const& in) { return in.tick >= now; });
    }

    void destroyPlayer(PlayerObject* player, GameObject* object) {
        PlayLayer::destroyPlayer(player, object);
        // skip the anticheat spike, noclip and repeat calls
        if (s_dead || object == m_anticheatSpike || !player->m_isDead) return;
        s_dead = true;

        int tick = static_cast<int>(m_gameState.m_currentProgress);
        checkDeath(tick);
        if (tick > s_bestTick) {
            s_bestTick = tick;
            s_best = s_run;
        }
    }
};
