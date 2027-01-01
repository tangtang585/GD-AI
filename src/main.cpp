#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>
using namespace geode::prelude;

// Experimental object-data prototype; not a trained or universal solver.
class $modify(GDAIPlayLayer, PlayLayer) {
    struct Fields { bool enabled = true; bool jumpHeld = false; float releaseTimer = 0.f; float cooldown = 0.f; };
    void postUpdate(float dt) {
        PlayLayer::postUpdate(dt);
        auto& f = m_fields;
        if (!f->enabled || !m_player1 || !m_objects) return;
        f->cooldown = std::max(0.f, f->cooldown - dt);
        if (f->jumpHeld && (f->releaseTimer -= dt) <= 0.f) {
            m_player1->releaseButton(PlayerButton::Jump);
            f->jumpHeld = false;
        }
        if (f->cooldown > 0.f) return;
        const float x = m_player1->getPositionX();
        float nearest = 100000.f;
        for (auto* obj : CCArrayExt<GameObject>(m_objects)) {
            if (!obj || obj->m_isDisabled || obj->m_objectID != 8) continue;
            const float dx = obj->getPositionX() - x;
            if (dx > 0.f && dx < nearest) nearest = dx;
        }
        if (nearest < 58.f && nearest > 34.f) {
            m_player1->pushButton(PlayerButton::Jump);
            f->jumpHeld = true; f->releaseTimer = 0.055f; f->cooldown = 0.22f;
        }
    }
    void onQuit() {
        if (m_player1 && m_fields->jumpHeld) m_player1->releaseButton(PlayerButton::Jump);
        PlayLayer::onQuit();
    }
};
