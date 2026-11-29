#pragma once
#include <Geode/Geode.hpp>
#include <Geode/ui/OverlayManager.hpp>

namespace gdt {
    // Un nodo dibujado por encima de todas las escenas.
    class OverlayPanel {
    public:
        // true si Geode lo vació (pasa al recargar texturas) y hay que redibujar
        bool lost() const { return m_node && !m_node->getParent(); }
        cocos2d::CCNode* clear() {
            if (this->lost()) m_node = nullptr;
            if (!m_node) {
                m_node = cocos2d::CCNode::create();
                geode::OverlayManager::get()->addChild(m_node);
            }
            m_node->removeAllChildren();
            return m_node;
        }
        void destroy() {
            if (m_node) m_node->removeFromParent();
            m_node = nullptr;
        }
    private:
        geode::Ref<cocos2d::CCNode> m_node;
    };
}
