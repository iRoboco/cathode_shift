#include "SelectionGlowNode.h"

#include <algorithm>

#include "renderer/backend/ProgramManager.h"
#include "renderer/backend/DepthStencilState.h"  // backend::StencilDescriptor

// =============================================================================
//  SelectionGlowNode.cpp — v2.1 (Axmol 2.11.3, сверено с исходниками):
//   - CallbackCommand имеет ПРИВАТНЫЙ деструктор -> не хранить членом.
//     Паттерн движка (RenderTexture.cpp): renderer->nextCallbackCommand() —
//     пуловая команда, владение у Renderer до исполнения очереди.
//   - ProgramState::setTexture: только (UniformLocation, slot, TextureBackend*)
//     или (TextureBackend*) — перегрузки по строке нет.
// =============================================================================

namespace
{
// Разрешение маски: 1/4 кадра — компромисс резкость/стоимость.
constexpr float kRtScale       = 0.25f;
constexpr int   kMinRtDim      = 64;
// Смещение блур-тапов в текселях RT (1 тексель ≈ 4 px экрана при kRtScale=0.25).
constexpr float kBlurRadiusTex = 1.6f;

ax::backend::ProgramState* makeProgramState(const char* vsKey, const char* fsKey)
{
    auto* program = ax::ProgramManager::getInstance()->loadProgram(
        vsKey, fsKey, ax::backend::VertexLayoutType::Unspec);
    if (!program)
        AXLOGE("[SelectionGlow] shader program missing: {} / {} — re-run CMake configure (axslcc)",
               vsKey, fsKey);
    else
        AXLOGI("[SelectionGlow] program ok: {} / {}", vsKey, fsKey);
    return program ? new ax::backend::ProgramState(program) : nullptr;
}
}  // namespace

SelectionGlowNode* SelectionGlowNode::create(ax::Camera* camera3D, VoxelRaycasterNode* raycaster)
{
    auto* n = new SelectionGlowNode();
    if (n && n->init(camera3D, raycaster))
        n->autorelease();
    else
        AX_SAFE_DELETE(n);
    return n;
}

bool SelectionGlowNode::init(ax::Camera* camera3D, VoxelRaycasterNode* raycaster)
{
    if (!Node::init())
        return false;
    _camera3D  = camera3D;
    _raycaster = raycaster;

    _proxy = buildProxyCube();
    AX_ASSERT(_proxy && "SelectionGlow: failed to build proxy cube");
    if (!_proxy)
        return false;
    _proxy->retain();

    rebuildTargets();
    scheduleUpdate();
    return true;
}

SelectionGlowNode::~SelectionGlowNode()
{
    AX_SAFE_RELEASE(_proxy);
    AX_SAFE_RELEASE(_rtA);
    AX_SAFE_RELEASE(_rtB);
    AX_SAFE_RELEASE(_spH);
    AX_SAFE_RELEASE(_spV);
    AX_SAFE_RELEASE(_spHalo);
}

void SelectionGlowNode::rebuildTargets()
{
    const auto frameSize = ax::Director::getInstance()->getGLView()->getFrameSize();
    const int  w = std::max(kMinRtDim, static_cast<int>(frameSize.width * kRtScale));
    const int  h = std::max(kMinRtDim, static_cast<int>(frameSize.height * kRtScale));
    const auto winSize = ax::Director::getInstance()->getVisibleSize();

    if (_rtA && static_cast<int>(_rtSize.width) == w && static_cast<int>(_rtSize.height) == h &&
        _screenSize.equals(winSize))
        return;

    AX_SAFE_RELEASE(_rtA);
    AX_SAFE_RELEASE(_rtB);
    AX_SAFE_RELEASE(_spH);
    AX_SAFE_RELEASE(_spV);
    AX_SAFE_RELEASE(_spHalo);

    _rtA = ax::RenderTexture::create(w, h, ax::backend::PixelFormat::RGBA8);
    _rtB = ax::RenderTexture::create(w, h, ax::backend::PixelFormat::RGBA8);
    _rtA->retain();
    _rtB->retain();
    _rtSize     = ax::Size(static_cast<float>(w), static_cast<float>(h));
    _screenSize = winSize;

    // Blur-спрайты живут в пиксельном пространстве своих RT;
    // фильтрация текстур RT — дефолтная (LINEAR + CLAMP_TO_EDGE).
    _spH = makePassSprite(_rtA->getSprite()->getTexture(), "custom/glow_blur_vs", "custom/glow_blur_fs",
                          ax::BlendFunc::DISABLE, _rtSize);
    _spV = makePassSprite(_rtB->getSprite()->getTexture(), "custom/glow_blur_vs", "custom/glow_blur_fs",
                          ax::BlendFunc::DISABLE, _rtSize);
    // Composite-спрайт на весь экран (point-пространство 2D-камеры).
    _spHalo = makePassSprite(_rtA->getSprite()->getTexture(), "custom/glow_add_vs", "custom/glow_add_fs",
                             ax::BlendFunc::ADDITIVE, winSize);

    if (_spH)
        if (auto* ps = _spH->getProgramState())
            if (auto loc = ps->getUniformLocation("u_blurDir"))
            {
                const ax::Vec2 d(kBlurRadiusTex / static_cast<float>(w), 0.0f);
                ps->setUniform(loc, &d, sizeof(d));
            }
    if (_spV)
        if (auto* ps = _spV->getProgramState())
            if (auto loc = ps->getUniformLocation("u_blurDir"))
            {
                const ax::Vec2 d(0.0f, kBlurRadiusTex / static_cast<float>(h));
                ps->setUniform(loc, &d, sizeof(d));
            }
}

ax::Sprite* SelectionGlowNode::makePassSprite(ax::Texture2D* tex, const char* vsKey, const char* fsKey,
                                              const ax::BlendFunc& blend, const ax::Size& size)
{
    auto* s  = ax::Sprite::createWithTexture(tex);
    auto* ps = makeProgramState(vsKey, fsKey);
    s->setProgramState(ps);
    if (ps)
    {
        // Проверенная перегрузка: (UniformLocation, slot, TextureBackend*).
        // Авто-биндинг u_texture для спрайтов с кастомным ProgramState
        // не гарантируется — биндим явно.
        if (auto loc = ps->getUniformLocation("u_texture"))
            ps->setTexture(loc, 0, tex->getBackendTexture());
    }
    s->setBlendFunc(blend);
    s->setContentSize(size);
    s->setPosition(size.width * 0.5f, size.height * 0.5f);
    s->retain();  // не добавляем в сцену — visit'им вручную
    return s;
}

ax::MeshRenderer* SelectionGlowNode::buildProxyCube()
{
    // Куб [-0.5, 0.5]^3, 6 граней × 4 вершины; раздув — через setScale.
    // Для каждой грани (n, u, v) выбраны так, что u × v = +n -> обход
    // (-u-v, +u-v, +u+v, -u+v) CCW для лицевой стороны (back-face culling
    // MeshRenderer не вырезает силуэт).
    const float e = 0.5f;
    const ax::Vec3 F[6][3] = {
        {{ e, 0, 0}, {0, 1, 0}, {0, 0, 1}},   // +X
        {{-e, 0, 0}, {0, 1, 0}, {0, 0,-1}},   // -X
        {{ 0, e, 0}, {0, 0, 1}, {1, 0, 0}},   // +Y
        {{ 0,-e, 0}, {0, 0,-1}, {1, 0, 0}},   // -Y
        {{ 0, 0, e}, {1, 0, 0}, {0, 1, 0}},   // +Z
        {{ 0, 0,-e}, {-1,0, 0}, {0, 1, 0}},   // -Z
    };

    std::vector<float> pos, nrm, uv;
    pos.reserve(24 * 3);
    nrm.reserve(24 * 3);
    uv.reserve(24 * 2);

    ax::IndexArray idx;
    for (int f = 0; f < 6; ++f)
    {
        const ax::Vec3 n = F[f][0].getNormalized();
        const ax::Vec3 u = F[f][1], v = F[f][2];
        const unsigned short base = static_cast<unsigned short>(f * 4);
        for (int c = 0; c < 4; ++c)
        {
            const float su = (c == 1 || c == 2) ? 1.0f : -1.0f;
            const float sv = (c >= 2) ? 1.0f : -1.0f;
            const ax::Vec3 p = F[f][0] + u * su + v * sv;
            pos.insert(pos.end(), {p.x, p.y, p.z});
            nrm.insert(nrm.end(), {n.x, n.y, n.z});
            uv.insert(uv.end(), {su * 0.5f + 0.5f, sv * 0.5f + 0.5f});
        }
        idx.emplace_back(base);
        idx.emplace_back(static_cast<unsigned short>(base + 1));
        idx.emplace_back(static_cast<unsigned short>(base + 2));
        idx.emplace_back(base);
        idx.emplace_back(static_cast<unsigned short>(base + 2));
        idx.emplace_back(static_cast<unsigned short>(base + 3));
    }

    auto* mesh = ax::Mesh::create(pos, nrm, uv, idx);
    auto* mr   = ax::MeshRenderer::create();
    mr->addMesh(mesh);
    mr->setProgramState(makeProgramState("custom/glow_mask_vs", "custom/glow_mask_fs"));

    // Прокси рисуется дважды: в mask-RT (цвет важен) и в default FB
    // (цвет ГЛУШИМ blend'ом ZERO/ZERO — пишем только стенсил).
    if (auto* mat = mr->getMaterial())
    {
        auto& sb = mat->getStateBlock();
        sb.setBlend(true);
        sb.setBlendFunc(ax::BlendFunc{ax::backend::BlendFactor::ZERO, ax::backend::BlendFactor::ZERO});
        sb.setDepthTest(true);
        sb.setDepthWrite(false);
    }
    return mr;
}

void SelectionGlowNode::updateProxyTransform()
{
    const auto& hit = *_raycaster->getLastHit();
    _proxy->setPosition3D(ax::Vec3(hit.bx + 0.5f, hit.by + 0.5f, hit.bz + 0.5f));
    // _outlineScale > 1: грани куба чуть перед поверхностью блока,
    // иначе depth-тест в стенсил-проходе z-fight'ится с террейном.
    _proxy->setScale(_outlineScale);
}

void SelectionGlowNode::update(float dt)
{
    Node::update(dt);

    _pulseTime += dt;

    rebuildTargets();  // no-op, пока не сменился размер кадра

    _active = (_raycaster && _raycaster->hasHit() && _rtA && _spHalo);
    setVisible(_active);
    if (!_active)
        return;

    updateProxyTransform();

    _spHalo->setColor(ax::Color3B(static_cast<GLubyte>(_color.r * 255.0f),
                                  static_cast<GLubyte>(_color.g * 255.0f),
                                  static_cast<GLubyte>(_color.b * 255.0f)));
    _spHalo->setOpacity(static_cast<GLubyte>(_color.a * 255.0f));

    const ax::Vec4 haloColor(_color.r, _color.g, _color.b, _color.a);
    if (auto* ps = _spHalo->getProgramState())
    {
        if (auto loc = ps->getUniformLocation("u_color"))
            ps->setUniform(loc, &haloColor, sizeof(haloColor));
        if (auto loc = ps->getUniformLocation("u_time"))  // пульсация
            ps->setUniform(loc, &_pulseTime, sizeof(_pulseTime));
    }
}

void SelectionGlowNode::visit(ax::Renderer* renderer, const ax::Mat4& parentTransform, uint32_t parentFlags)
{
    if (!_active)
        return;

    const ax::Mat4 identity;

    // --- [1] Маска: RT_A ← силуэт прокси ---
    // Матрица ViewProj 3D-камеры × Model пишется ВРУЧНУЮ в u_maskVP:
    // внутри RT projection-стек подменён, авто-MVP дал бы двойную проекцию.
    {
        ax::Mat4 model;
        ax::Mat4::createTranslation(_proxy->getPosition3D(), &model);
        model.scale(_proxy->getScaleX(), _proxy->getScaleY(), _proxy->getScaleZ());
        const ax::Mat4 maskVP = _camera3D->getViewProjectionMatrix() * model;
        if (auto* ps = _proxy->getProgramState())
            if (auto loc = ps->getUniformLocation("u_maskVP"))
                ps->setUniform(loc, maskVP.m, sizeof(maskVP));
    }
    _rtA->beginWithClear(0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0);
    _proxy->visit(renderer, identity, parentFlags);
    _rtA->end();

    // --- [2] H-blur: RT_B ← RT_A ---
    _rtB->beginWithClear(0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0);
    _spH->visit(renderer, identity, parentFlags);
    _rtB->end();

    // --- [3] V-blur: RT_A ← RT_B ---
    _rtA->beginWithClear(0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0);
    _spV->visit(renderer, identity, parentFlags);
    _rtA->end();

    ax::backend::DepthStencilDescriptor savedDs{};
    if (_stencilPunch)
    {
        // Состояние стенсила трогаем только на время прохода и возвращаем как было
        // (Renderer хранит один общий дескриптор на все последующие команды кадра).
        savedDs = renderer->getDepthStencilDesc();

        // --- [4] стенсил: REPLACE ref=1. Пуловая команда рендера —
        //         именно так делает RenderTexture (nextCallbackCommand),
        //         CallbackCommand нельзя хранить членом (private dtor) ---
        auto* cmdOn = renderer->nextCallbackCommand();
        cmdOn->init(0.0f);
        cmdOn->func = []() {
            auto* r = ax::Director::getInstance()->getRenderer();
            if (!r)
                return;
            auto d = r->getDepthStencilDesc();
            using SO = ax::backend::StencilOperation;
            using CF = ax::backend::CompareFunction;
            const ax::backend::StencilDescriptor writeOp{SO::KEEP, SO::KEEP, SO::REPLACE,
                                                         CF::ALWAYS, 0xFF, 0xFF};
            d.frontFaceStencil = writeOp;
            d.backFaceStencil  = writeOp;
            r->setDepthStencilDesc(d);
        };
        renderer->addCommand(cmdOn);

        // --- [5] прокси в default FB: цвет off, стенсил=1 на силуэте ---
        _proxy->visit(renderer, identity, parentFlags);

        // --- [6] стенсил: NOTEQUAL 1 (чтение, write=0) ---
        auto* cmdOff = renderer->nextCallbackCommand();
        cmdOff->init(0.0f);
        cmdOff->func = []() {
            auto* r = ax::Director::getInstance()->getRenderer();
            if (!r)
                return;
            auto d = r->getDepthStencilDesc();
            using SO = ax::backend::StencilOperation;
            using CF = ax::backend::CompareFunction;
            const ax::backend::StencilDescriptor readOp{SO::KEEP, SO::KEEP, SO::KEEP,
                                                        CF::NOT_EQUAL, 0xFF, 0x00};
            d.frontFaceStencil = readOp;
            d.backFaceStencil  = readOp;
            r->setDepthStencilDesc(d);
        };
        renderer->addCommand(cmdOff);
    }

    // --- [7] halo: экран += rim+soft(RT_A) ---
    _spHalo->visit(renderer, identity, parentFlags);

    if (_stencilPunch)
    {
        // --- [8] вернуть стенсил-состояние, чтобы не влиять на следующие ноды кадра ---
        auto* cmdRestore = renderer->nextCallbackCommand();
        cmdRestore->init(0.0f);
        cmdRestore->func = [savedDs]() {
            if (auto* r = ax::Director::getInstance()->getRenderer())
                r->setDepthStencilDesc(savedDs);
        };
        renderer->addCommand(cmdRestore);
    }
}
