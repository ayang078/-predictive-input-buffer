#pragma once

// Included after the Geode bindings. All coordinates are logical Cocos units;
// the view scales turn the mark and its inset into framebuffer pixels.
namespace assist {

class OffDot final : public cocos2d::CCLayerColor {
    static constexpr auto id = "basu.input-buffer/assistance-off-dot";
    static constexpr float fillPixels = 4.f;
    static constexpr float borderPixels = 1.f;
    static constexpr float outerPixels = fillPixels + 2.f * borderPixels;
    static constexpr float insetPixels = 6.f;
    cocos2d::CCLayerColor* fill_ = nullptr;
    float drawnX_ = 0.f;
    float drawnY_ = 0.f;

    bool initDot() {
        if (!initWithColor({12, 14, 13, 255}, outerPixels, outerPixels)) return false;
        fill_ = cocos2d::CCLayerColor::create({45, 255, 53, 255}, fillPixels, fillPixels);
        if (!fill_) return false;
        fill_->setAnchorPoint({0.f, 0.f});
        addChild(fill_);
        return true;
    }

    void visit() override {
        auto* layer = static_cast<PlayLayer*>(getParent());
        if (!isVisible() || !layer || layer->m_isPaused || layer->m_levelEndAnimationStarted ||
            !layer->m_player1 || layer->m_player1->m_isDead ||
            (layer->m_gameState.m_isDualMode && layer->m_player2 && layer->m_player2->m_isDead)) {
            return;
        }

        auto* view = cocos2d::CCEGLView::sharedOpenGLView();
        if (!view) return;
        auto const sx = view->getScaleX();
        auto const sy = view->getScaleY();
        // Ignore an uninitialized/minimized viewport instead of drawing a large mark.
        if (!(sx > 0.f && sy > 0.f)) return;
        auto const px = 1.f / sx;
        auto const py = 1.f / sy;
        auto const front = view->getVisibleOrigin();
        auto const visible = view->getVisibleSize();
        if (!(visible.width >= (insetPixels + outerPixels) * px &&
              visible.height >= (insetPixels + outerPixels) * py)) return;

        if (px != drawnX_ || py != drawnY_) {
            setContentSize({outerPixels * px, outerPixels * py});
            fill_->setContentSize({fillPixels * px, fillPixels * py});
            fill_->setPosition({borderPixels * px, borderPixels * py});
            drawnX_ = px;
            drawnY_ = py;
        }
        cocos2d::CCPoint const position {
            front.x + insetPixels * px, front.y + visible.height - (insetPixels + outerPixels) * py
        };
        auto const current = getPosition();
        if (current.x != position.x || current.y != position.y) setPosition(position);
        CCLayerColor::visit();
    }

public:
    static void sync(PlayLayer* layer, bool enabled) {
        if (!layer) return;
        auto* old = layer->getChildByID(id);
        if (enabled) {
            if (old) old->removeFromParentAndCleanup(true);
        } else if (!old) {
            auto* dot = new OffDot;
            if (!dot->initDot()) {
                delete dot;
                return;
            }
            dot->autorelease();
            dot->setID(id);
            dot->setAnchorPoint({0.f, 0.f});
            // Below the opaque generation cover (999), above gameplay.
            layer->addChild(dot, 998);
        }
    }
};

}
