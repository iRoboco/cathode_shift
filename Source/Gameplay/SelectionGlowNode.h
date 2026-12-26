#pragma once
#include "axmol.h"
#include "VoxelRaycaster.h"

/**
 * @file SelectionGlowNode.h
 * @brief Светящийся контур прицела: mask-RT + separable blur + additive
 *        composite со стенсил-вырезом блока (Уровень 4, v2.1).
 *
 * Порядок исполнения (команды depth=0 -> корзина GLOBALZ_ZERO, после 3D-сцены):
 *   [1] RT_A <- силуэт статического прокси-куба
 *   [2] RT_B <- H-blur(RTA)
 *   [3] RT_A <- V-blur(RTB)
 *   [4] nextCallbackCommand: setDepthStencilDesc(REPLACE ref=1)
 *   [5] прокси в default FB: blend ZERO/ZERO, depthTest ON write OFF
 *   [6] nextCallbackCommand: setDepthStencilDesc(NOTEQUAL 1, write=0)
 *   [7] halo: экран += rim+soft(RT_A), аддитив, стенсил-вырез
 *
 * Добавляйте в сцену ДО подводного оверлея.
 */
class SelectionGlowNode : public ax::Node
{
public:
    static SelectionGlowNode* create(ax::Camera* camera3D, VoxelRaycasterNode* raycaster);

    bool init(ax::Camera* camera3D, VoxelRaycasterNode* raycaster);
    ~SelectionGlowNode() override;

    /// Цвет свечения (halo). Трекается в GameScene из тех же лямбд onHit.
    void setGlowColor(const ax::Color4F& c) noexcept { _color = c; }

    /// Масштаб прокси: 1.002 = по границе блока (раздув против z-fight),
    /// 1.02 = «объёмная» рамка.
    void setOutlineScale(float s) noexcept { _outlineScale = s; }

    /// Стенсил-вырез (п.4-6). Если false — свечение рисуется и по блоку.
    void setStencilPunchEnabled(bool e) noexcept { _stencilPunch = e; }

    void update(float dt) override;

protected:
    void visit(ax::Renderer* renderer, const ax::Mat4& parentTransform, uint32_t parentFlags) override;

private:
    ax::MeshRenderer* buildProxyCube();
    ax::Sprite* makePassSprite(ax::Texture2D* tex, const char* vsKey, const char* fsKey,
                               const ax::BlendFunc& blend, const ax::Size& size);
    void rebuildTargets();
    void updateProxyTransform();  // позиция/масштаб прокси из lastHit

    ax::Camera* _camera3D          = nullptr;
    VoxelRaycasterNode* _raycaster = nullptr;

    ax::MeshRenderer* _proxy = nullptr;          // статический куб (24v/36i)
    ax::Sprite *_spH = nullptr, *_spV = nullptr; // blur-проходы (в RT)
    ax::Sprite* _spHalo = nullptr;               // composite (на экран)

    ax::RenderTexture* _rtA = nullptr;           // маска -> потом V-blur
    ax::RenderTexture* _rtB = nullptr;           // H-blur
    ax::Size _rtSize;
    ax::Size _screenSize;

    ax::Color4F _color{1.0f, 1.0f, 1.0f, 0.55f};
    float _pulseTime  = 0.0f;  // аккумулятор для пульсации (u_time в glow_add.frag)
    float _outlineScale = 1.002f;  // >1, чтобы силуэт проходил depth-тест
    bool _stencilPunch  = true;
    bool _active        = false;
};
