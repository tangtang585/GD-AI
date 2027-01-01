#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <algorithm>

using namespace geode::prelude;

// Offline adaptive spike-jump prototype.
// It learns only a timing offset from observed spike clears and deaths.
// No network connection, external model, or API key is used.
class $modify(GDAIPlayLayer, PlayLayer) {
    struct Fields {
        bool enabled = true;
        bool jumpHeld = false;
        bool initialized = false;
        bool pendingSpike = false;
        float releaseTimer = 0.f;
        float cooldown = 0.f;
        float triggerDistance = 58.f;
        float pendingSpikeX = 0.f;
        float lastPlayerX = 0.f;
        int successfulJumps = 0;
        int failedJumps = 0;
    };

    void loadLearning() {
        auto& f = m_fields;
        if (f->initialized) return;

        f->triggerDistance = std::clamp(
            Mod::get()->getSavedValue<float>("learned-trigger-distance", 58.f),
            42.f, 72.f
        );
        f->successfulJumps = Mod::get()->getSavedValue<int>("successful-jumps", 0);
        f->failedJumps = Mod::get()->getSavedValue<int>("failed-jumps", 0);
        f->initialized = true;
    }

    void saveLearning() {
        auto& f = m_fields;
        Mod::get()->setSavedValue<float>("learned-trigger-distance", f->triggerDistance);
        Mod::get()->setSavedValue<int>("successful-jumps", f->successfulJumps);
        Mod::get()->setSavedValue<int>("failed-jumps", f->failedJumps);
    }

    void postUpdate(float dt) {
        PlayLayer::postUpdate(dt);
        loadLearning();

        auto& f = m_fields;
        if (!f->enabled || !m_player1 || !m_objects) return;

        f->cooldown = std::max(0.f, f->cooldown - dt);

        if (f->jumpHeld && (f->releaseTimer -= dt) <= 0.f) {
            m_player1->releaseButton(PlayerButton::Jump);
            f->jumpHeld = false;
        }

        const float x = m_player1->getPositionX();

        // A manual restart also clears an unfinished training sample.
        if (f->lastPlayerX > 100.f && x < f->lastPlayerX - 100.f) {
            f->pendingSpike = false;
        }
        f->lastPlayerX = x;

        // Passing the tracked spike safely counts as a successful sample.
        if (f->pendingSpike && x > f->pendingSpikeX + 30.f) {
            f->pendingSpike = false;
            ++f->successfulJumps;

            // Every few clears, cautiously try a slightly later jump.
            if (f->successfulJumps % 3 == 0) {
                f->triggerDistance = std::max(42.f, f->triggerDistance - 0.5f);
            }
            saveLearning();
        }

        if (f->pendingSpike || f->cooldown > 0.f) return;

        float nearest = 100000.f;
        for (auto* obj : CCArrayExt<GameObject>(m_objects)) {
            if (!obj || obj->m_isDisabled || obj->m_objectID != 8) continue;
            const float dx = obj->getPositionX() - x;
            if (dx > 0.f && dx < nearest) nearest = dx;
        }

        // The learned distance shifts the jump window for later attempts.
        if (nearest < f->triggerDistance && nearest > f->triggerDistance - 18.f) {
            m_player1->pushButton(PlayerButton::Jump);
            f->jumpHeld = true;
            f->releaseTimer = 0.055f;
            f->cooldown = 0.22f;
            f->pendingSpike = true;
            f->pendingSpikeX = x + nearest;
        }
    }

    // A death while a spike sample is pending means the jump was too late.
    void destroyPlayer(PlayerObject* player, GameObject* object) {
        loadLearning();
        auto& f = m_fields;

        if (player == m_player1 && f->pendingSpike) {
            f->pendingSpike = false;
            ++f->failedJumps;
            f->triggerDistance = std::min(72.f, f->triggerDistance + 1.5f);
            saveLearning();
        }

        PlayLayer::destroyPlayer(player, object);
    }

    void onQuit() {
        if (m_player1 && m_fields->jumpHeld) {
            m_player1->releaseButton(PlayerButton::Jump);
        }
        PlayLayer::onQuit();
    }
};
