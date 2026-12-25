#include "Gameplay/VoxelTargetVisuals.h"
#include "VoxelRaycaster.h"
#include "ChunkMeshBuilder.h"
#include "VoronoiMeshBuilder.h"
#include "renderer/backend/ProgramManager.h"
#include "renderer/backend/ProgramState.h"

USING_NS_AX;

bool VoxelTargetVisuals::init(ax::Node* owner, ChunkManager* mgr)
{
    if (!owner || !mgr)
        return false;
    _owner = owner;
    _mgr = mgr;
    // ============================================================================
    //  ЕДИНОВРЕМЕННАЯ ИНИЦИАЛИЗАЦИЯ РЕНДЕРЕРОВ (Оптимизация производительности)
    //  Вместо пересоздания MeshRenderer при каждом изменении хита, создаём их
    //  один раз в init(). Это снижает нагрузку на граф сцены и менеджер памяти.
    // ============================================================================
    auto createCachedMaterial = [this]() -> ax::MeshMaterial* {
        auto* mat = ax::MeshMaterial::createBuiltInMaterial(ax::MeshMaterial::MaterialType::UNLIT, false);
        if (mat)
        {
            ax::BlendFunc blend{};
            blend.src = ax::backend::BlendFactor::SRC_ALPHA;
            blend.dst = ax::backend::BlendFactor::ONE_MINUS_SRC_ALPHA;
            mat->getStateBlock().setBlend(true);
            mat->getStateBlock().setBlendFunc(blend);
            mat->getStateBlock().setDepthWrite(false);  // Не ломаем Z-буфер
            mat->getStateBlock().setDepthTest(true);

            // [CRITICAL] Сохраняем материал для применения ПОСЛЕ добавления меша.
            // retain() гарантирует, что объект не будет удалён пулом autorelease до onExit().
            mat->retain();
        }
        return mat;
    };

    _highlightMaterial = createCachedMaterial();
    _previewMaterial   = createCachedMaterial();
    _terrainAtlas = mgr->getTerrainAtlas();

    auto setupCachedRenderer = [&](DynamicMeshRenderer*& renderer) {
        auto* dynRenderer = new (std::nothrow) DynamicMeshRenderer();
        if (dynRenderer && dynRenderer->init())
        {
            dynRenderer->autorelease();
            renderer = dynRenderer;
            renderer->setCameraMask(static_cast<unsigned short>(ax::CameraFlag::USER1));
            renderer->setVisible(false);
            _owner->addChild(renderer);  // Добавляем в граф, но НЕ вызываем setMaterial() здесь!
        }
        else
        {
            AX_SAFE_DELETE(dynRenderer);
        }
    };

    setupCachedRenderer(_faceHighlightRenderer);
    setupCachedRenderer(_placePreviewRenderer);


    // ============================================================================
    //  Шейдер прицела по реальной грани (custom/highlight_*).
    //  Вершины buildBlockFace запекаются в МИРОВЫХ координатах → u_chunkOrigin = 0,
    //  тогда хэши узлов дрожания в шейдере совпадают с террейном бит-в-бит.
    //  u_time и u_tintColor тикаются каждый кадр в update() (tickShaderUniforms).
    // ============================================================================
    if (_mgr->isVoronoiTerrain())
    {
        if (auto* program = ax::ProgramManager::getInstance()->loadProgram(
                "custom/highlight_vs", "custom/highlight_fs", ax::backend::VertexLayoutType::Unspec))
        {
            _highlightPS = new ax::backend::ProgramState(program);
            if (auto* previewProgram = ax::ProgramManager::getInstance()->loadProgram(
                    "custom/highlight_vs", "custom/preview_fs", ax::backend::VertexLayoutType::Unspec))
                _previewPS = new ax::backend::ProgramState(previewProgram);
            const ax::Vec3 zero = ax::Vec3::ZERO;
            for (auto* ps : {_highlightPS, _previewPS})
            {
                if (!ps)
                    continue;
                if (auto loc = ps->getUniformLocation("u_chunkOrigin"))
                    ps->setUniform(loc, &zero, sizeof(ax::Vec3));
                if (ps == _previewPS && _terrainAtlas)
                    ps->setTexture(ps->getUniformLocation("u_tex0"), 0, _terrainAtlas->getBackendTexture());
            }
        }
        else
        {
            AXLOGW("[VoxelRaycaster] custom/highlight_* не собран — прицел откатится на сеточный квад");
        }
    }

    return true;
}

void VoxelTargetVisuals::tick(float dt)
{
    // Время берём из GameScene, чтобы прицел двигался синхронно с террейном.
    _terrainAtlas = _mgr->getTerrainAtlas();
    if (_previewPS && _terrainAtlas)
        _previewPS->setTexture(_previewPS->getUniformLocation("u_tex0"), 0, _terrainAtlas->getBackendTexture());
    tickShaderUniforms();
}

void VoxelTargetVisuals::updateDust(float dt, const VoxelHit& hit)
{
    _dustSpawnAccum += dt;
    if (_dustSpawnAccum >= 0.08f)
    {
        _dustSpawnAccum = 0.0f;
        spawnDustParticle(hit);
    }
}

// ============================================================================
//  Меш-билдинг частиц спецэффектов (фрагментов)
// ============================================================================
ax::Mesh* VoxelTargetVisuals::createCubeMesh(float size, BlockId blockId)
{
    std::vector<ChunkVertex> verts;
    ax::IndexArray inds;

    auto addFace = [&](const ChunkVertex& v0, const ChunkVertex& v1, const ChunkVertex& v2, const ChunkVertex& v3) {
        uint16_t base = static_cast<uint16_t>(verts.size());
        verts.insert(verts.end(), {v0, v1, v2, v3});
        inds.emplace_back<uint16_t>(base + 0);
        inds.emplace_back<uint16_t>(base + 1);
        inds.emplace_back<uint16_t>(base + 2);
        inds.emplace_back<uint16_t>(base + 0);
        inds.emplace_back<uint16_t>(base + 2);
        inds.emplace_back<uint16_t>(base + 3);
    };

    auto uv = calculateTileUV(getBlockTileIndex(blockId, 2));
    float u = uv[0], v = uv[1], u2 = uv[2], v2 = uv[3];
    float s = size;

    // 6 граней куба с центром в (0,0,0)
    addFace({s, 0, 0, u, v}, {s, s, 0, u, v2}, {s, s, s, u2, v2}, {s, 0, s, u2, v});  // +X
    addFace({0, 0, s, u, v}, {0, s, s, u, v2}, {0, s, 0, u2, v2}, {0, 0, 0, u2, v});  // -X
    addFace({0, s, s, u, v2}, {s, s, s, u2, v2}, {s, s, 0, u2, v}, {0, s, 0, u, v});  // +Y
    addFace({0, 0, 0, u, v2}, {s, 0, 0, u2, v2}, {s, 0, s, u2, v}, {0, 0, s, u, v});  // -Y
    addFace({0, 0, s, u, v}, {s, 0, s, u2, v}, {s, s, s, u2, v2}, {0, s, s, u, v2});  // +Z
    addFace({s, 0, 0, u2, v}, {0, 0, 0, u, v}, {0, s, 0, u, v2}, {s, s, 0, u2, v2});  // -Z

    return createMesh(verts, inds, _terrainAtlas);
}

void VoxelTargetVisuals::spawnDustParticle(const VoxelHit& hit)
{
    // Случайная точка на поверхности блока
    auto randF = [](float lo, float hi) { return lo + (hi - lo) * (rand() / float(RAND_MAX)); };

    BreakParticle p;
    p.blockId     = hit.blockId;
    p.size        = randF(0.04f, 0.10f);
    p.maxLifetime = randF(0.3f, 0.6f);
    p.lifetime    = p.maxLifetime;

    // Позиция — случайная точка на грани
    ax::Vec3 base(hit.bx + 0.5f, hit.by + 0.5f, hit.bz + 0.5f);
    ax::Vec3 n = hit.normal;

    // Два касательных вектора к нормали
    ax::Vec3 tang, bitang;
    if (std::abs(n.x) > 0.5f)
    {
        tang   = {0, 1, 0};
        bitang = {0, 0, 1};
    }
    else if (std::abs(n.y) > 0.5f)
    {
        tang   = {1, 0, 0};
        bitang = {0, 0, 1};
    }
    else
    {
        tang   = {1, 0, 0};
        bitang = {0, 1, 0};
    }

    float tx   = randF(-0.4f, 0.4f);
    float bx2  = randF(-0.4f, 0.4f);
    p.position = base + n * 0.51f + tang * tx + bitang * bx2;

    // Скорость — от грани + случайный разброс
    p.velocity = n * randF(0.5f, 2.0f) + tang * randF(-1.0f, 1.0f) + bitang * randF(-1.0f, 1.0f) +
                 ax::Vec3(0, randF(0.5f, 1.5f), 0);  // чуть вверх

    // Создаём рендерер
    auto* mesh = createCubeMesh(p.size, p.blockId);
    if (!mesh)
        return;

    auto* rend = new (std::nothrow) DynamicMeshRenderer();
    if (!rend || !rend->init())
    {
        AX_SAFE_DELETE(rend);
        return;
    }
    rend->autorelease();
    rend->addMesh(mesh);

    auto* mat = ax::MeshMaterial::createBuiltInMaterial(ax::MeshMaterial::MaterialType::UNLIT, false);
    if (mat)
    {
        mat->setTexture(_terrainAtlas, ax::NTextureData::Usage::Diffuse);
        ax::BlendFunc blend{};
        blend.src = ax::backend::BlendFactor::SRC_ALPHA;
        blend.dst = ax::backend::BlendFactor::ONE_MINUS_SRC_ALPHA;
        mat->getStateBlock().setBlend(true);
        mat->getStateBlock().setBlendFunc(blend);
        rend->setMaterial(mat);
    }
    rend->setCameraMask(static_cast<unsigned short>(ax::CameraFlag::USER1));
    rend->setPosition3D(p.position);
    rend->setVisible(true);
    _owner->addChild(rend);

    p.renderer = rend;
    _particles.push_back(p);
}

void VoxelTargetVisuals::spawnBreakFragments(const VoxelHit& hit)
{
    auto randF = [](float lo, float hi) { return lo + (hi - lo) * (rand() / float(RAND_MAX)); };

    // 8–12 фрагментов
    int count = 8 + (rand() % 5);
    for (int i = 0; i < count; ++i)
    {
        BreakFragment f;
        f.blockId         = hit.blockId;
        f.size            = randF(0.12f, 0.28f);
        f.maxLifetime     = randF(0.5f, 1.0f);
        f.lifetime        = f.maxLifetime;
        f.rotation        = ax::Vec3::ZERO;
        f.angularVelocity = ax::Vec3(randF(-180, 180), randF(-180, 180), randF(-180, 180));

        // Стартовая позиция — внутри блока
        f.position = ax::Vec3(hit.bx + randF(0.1f, 0.9f), hit.by + randF(0.1f, 0.9f), hit.bz + randF(0.1f, 0.9f));

        // Скорость — от центра блока во все стороны
        ax::Vec3 center(hit.bx + 0.5f, hit.by + 0.5f, hit.bz + 0.5f);
        ax::Vec3 dir = f.position - center;
        if (dir.length() < 0.01f)
            dir = ax::Vec3(randF(-1, 1), randF(-1, 1), randF(-1, 1));
        dir.normalize();
        f.velocity = dir * randF(2.0f, 5.0f) + ax::Vec3(0, randF(1.0f, 3.0f), 0);

        auto* mesh = createCubeMesh(f.size, f.blockId);
        if (!mesh)
            continue;

        auto* rend = new (std::nothrow) DynamicMeshRenderer();
        if (!rend || !rend->init())
        {
            AX_SAFE_DELETE(rend);
            continue;
        }
        rend->autorelease();
        rend->addMesh(mesh);

        auto* mat = ax::MeshMaterial::createBuiltInMaterial(ax::MeshMaterial::MaterialType::UNLIT, false);
        if (mat)
        {
            mat->setTexture(_terrainAtlas, ax::NTextureData::Usage::Diffuse);
            ax::BlendFunc blend{};
            blend.src = ax::backend::BlendFactor::SRC_ALPHA;
            blend.dst = ax::backend::BlendFactor::ONE_MINUS_SRC_ALPHA;
            mat->getStateBlock().setBlend(true);
            mat->getStateBlock().setBlendFunc(blend);
            mat->getStateBlock().setDepthWrite(false);
            rend->setMaterial(mat);
        }
        rend->setCameraMask(static_cast<unsigned short>(ax::CameraFlag::USER1));
        rend->setPosition3D(f.position);
        rend->setVisible(true);
        _owner->addChild(rend);

        f.renderer = rend;
        _fragments.push_back(f);
    }
}

void VoxelTargetVisuals::updateParticles(float dt)
{
    const float gravity = -9.8f;

    // Обновляем пылевые частицы
    for (auto& p : _particles)
    {
        if (p.lifetime <= 0.0f || !p.renderer)
            continue;
        p.lifetime -= dt;
        p.velocity.y += gravity * dt;
        p.position += p.velocity * dt;

        float alpha = std::clamp(p.lifetime / p.maxLifetime, 0.0f, 1.0f);
        // Масштаб: чуть уменьшается со временем
        float scale = 0.5f + 0.5f * alpha;

        p.renderer->setPosition3D(p.position);
        p.renderer->setScale(scale);
        p.renderer->setOpacity(static_cast<uint8_t>(alpha * 200));

        if (p.lifetime <= 0.0f)
            p.renderer->setVisible(false);
    }

    // Обновляем фрагменты
    for (auto& f : _fragments)
    {
        if (f.lifetime <= 0.0f || !f.renderer)
            continue;
        f.lifetime -= dt;
        f.velocity.y += gravity * dt;
        // Трение воздуха
        f.velocity *= (1.0f - dt * 1.5f);
        f.position += f.velocity * dt;
        f.rotation += f.angularVelocity * dt;

        float alpha = std::clamp(f.lifetime / f.maxLifetime, 0.0f, 1.0f);
        // Плавное исчезновение в последние 40% времени жизни
        float opacity = (alpha < 0.4f) ? (alpha / 0.4f) : 1.0f;

        f.renderer->setPosition3D(f.position);
        f.renderer->setRotation3D(f.rotation);
        f.renderer->setOpacity(static_cast<uint8_t>(opacity * 255));

        if (f.lifetime <= 0.0f)
            f.renderer->setVisible(false);
    }

    // Очищаем мёртвые
    cleanupParticles();
}

void VoxelTargetVisuals::cleanupParticles()
{
    _particles.erase(std::remove_if(_particles.begin(), _particles.end(),
                                    [this](BreakParticle& p) {
        if (p.lifetime <= 0.0f && p.renderer)
        {
            p.renderer->removeFromParentAndCleanup(true);
            p.renderer = nullptr;
            return true;
        }
        return false;
    }),
                     _particles.end());

    _fragments.erase(std::remove_if(_fragments.begin(), _fragments.end(),
                                    [this](BreakFragment& f) {
        if (f.lifetime <= 0.0f && f.renderer)
        {
            f.renderer->removeFromParentAndCleanup(true);
            f.renderer = nullptr;
            return true;
        }
        return false;
    }),
                     _fragments.end());
}

// ============================================================================
//  Тик uniform'ов шейдера прицела (u_time + u_tintColor)
// ============================================================================

void VoxelTargetVisuals::tickShaderUniforms()
{
    auto tick = [this](ax::backend::ProgramState* ps, const ax::Color4F& color) {
        if (!ps)
            return;
        if (auto loc = ps->getUniformLocation("u_time"))
            ps->setUniform(loc, &_animTime, sizeof(float));
        if (auto loc = ps->getUniformLocation("u_tintColor"))
            ps->setUniform(loc, &color, sizeof(ax::Color4F));
    };
    tick(_highlightPS, _faceColor);
    tick(_previewPS, _previewColor);
}

// ============================================================================
//  Прицел по реальной грани: общий хелпер воронои-пути
// ============================================================================
//
//  Строит полигон видимой грани (ячейка Вороного + желейное смещение) в мировых
//  координатах. Возвращает nullptr, если воронои-режим выключен, шейдер не собран
//  или грань не существует — вызывающий код откатывается на сеточный квад.
ax::Mesh* VoxelTargetVisuals::createVoronoiFaceMesh(const VoxelHit& hit, float pushOut, float insetScale)
{
    if (!_mgr || !_mgr->isVoronoiTerrain() || !_highlightPS)
        return nullptr;
    if (hit.normal == Vec3::ZERO)
        return nullptr;

    std::vector<voronoi::Vertex> vverts;
    ax::IndexArray vind(ax::backend::IndexFormat::U_INT);

    // Акцессор блоков по целым мировым координатам (через потокобезопасный API менеджера).
    // ВАЖНО: повторяем допущения buildChunkMesh — диагональные чанки и чанки выше/ниже
    // считаются воздухом, иначе желейное смещение угловых колонок разъедется с мешем.
    const ChunkKey hitChunk = ChunkManager::worldToChunk(Vec3{static_cast<float>(hit.bx) + 0.5f,
                                                              static_cast<float>(hit.by) + 0.5f,
                                                              static_cast<float>(hit.bz) + 0.5f});
    auto blockAtWorld = [this, hitChunk](int x, int y, int z) -> BlockId {
        const Vec3 p{static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f, static_cast<float>(z) + 0.5f};
        const ChunkKey k = ChunkManager::worldToChunk(p);
        if (k.y != hitChunk.y || (k.x != hitChunk.x && k.z != hitChunk.z))
            return BLOCK_AIR;  // как blockAt() билдера: вне чанка и 4 боковых соседей — воздух
        return _mgr->getBlockAtWorldPos(p);
    };

    if (!voronoi::buildBlockFace(_mgr->getBiomeConfig(), blockAtWorld, hit.bx, hit.by, hit.bz,
                                 static_cast<int>(hit.normal.x), static_cast<int>(hit.normal.y),
                                 static_cast<int>(hit.normal.z), pushOut, insetScale, vverts, vind))
        return nullptr;

    return voronoi::createMesh(vverts, vind, _terrainAtlas);
}

// ============================================================================
//  Меш-билдинг: highlight грани (тонкий блок со смещением)
// ============================================================================

ax::Mesh* VoxelTargetVisuals::createFaceHighlightMesh(const VoxelHit& hit)
{
    if (hit.normal == Vec3::ZERO)
        return nullptr;

    // Воронои-путь: точный полигон видимой грани (+0.004 по нормали против z-fighting)
    if (auto* mesh = createVoronoiFaceMesh(hit, 0.0f, 1.0f))
    {
        _faceMeshIsVoronoi = true;
        return mesh;
    }
    _faceMeshIsVoronoi = false;  // откат на сеточный квад (UNLIT, без кастомного шейдера)

    Vec3 offset(static_cast<float>(hit.bx) + hit.normal.x * 0.002f, static_cast<float>(hit.by) + hit.normal.y * 0.002f,
                static_cast<float>(hit.bz) + hit.normal.z * 0.002f);

    std::vector<ChunkVertex> verts;
    ax::IndexArray inds;

    auto addFace = [&](const ChunkVertex& v0, const ChunkVertex& v1, const ChunkVertex& v2, const ChunkVertex& v3) {
        uint16_t baseIdx = static_cast<uint16_t>(verts.size());
        verts.insert(verts.end(), {v0, v1, v2, v3});
        inds.emplace_back<uint16_t>(baseIdx + 0);
        inds.emplace_back<uint16_t>(baseIdx + 1);
        inds.emplace_back<uint16_t>(baseIdx + 2);
        inds.emplace_back<uint16_t>(baseIdx + 0);
        inds.emplace_back<uint16_t>(baseIdx + 2);
        inds.emplace_back<uint16_t>(baseIdx + 3);
    };

    int face            = hit.normal.y > 0.5f    ? 2
                          : hit.normal.y < -0.5f ? 3
                          : hit.normal.x > 0.5f  ? 0
                          : hit.normal.x < -0.5f ? 1
                          : hit.normal.z > 0.5f  ? 4
                                                 : 5;
    auto [u, v, u2, v2] = calculateTileUV(getBlockTileIndex(hit.blockId, face));

    float x0 = offset.x, x1 = offset.x + 1.0f;
    float y0 = offset.y, y1 = offset.y + 1.0f;
    float z0 = offset.z, z1 = offset.z + 1.0f;

    const float e = 0.001f;
    if (hit.normal.x > 0.5f)
    {  // +X
        addFace({x1 + e, y0 - e, z0 - e, u, v}, {x1 + e, y1 + e, z0 - e, u, v2}, {x1 + e, y1 + e, z1 + e, u2, v2},
                {x1 + e, y0 - e, z1 + e, u2, v});
    }
    else if (hit.normal.x < -0.5f)
    {  // -X
        addFace({x0 - e, y0 - e, z1 + e, u2, v}, {x0 - e, y1 + e, z1 + e, u2, v2}, {x0 - e, y1 + e, z0 - e, u, v2},
                {x0 - e, y0 - e, z0 - e, u, v});
    }
    else if (hit.normal.y > 0.5f)
    {  // +Y
        addFace({x0 - e, y1 + e, z1 + e, u, v2}, {x1 + e, y1 + e, z1 + e, u2, v2}, {x1 + e, y1 + e, z0 - e, u2, v},
                {x0 - e, y1 + e, z0 - e, u, v});
    }
    else if (hit.normal.y < -0.5f)
    {  // -Y
        addFace({x0 - e, y0 - e, z0 - e, u, v2}, {x1 + e, y0 - e, z0 - e, u2, v2}, {x1 + e, y0 - e, z1 + e, u2, v},
                {x0 - e, y0 - e, z1 + e, u, v});
    }
    else if (hit.normal.z > 0.5f)
    {  // +Z
        addFace({x0 - e, y0 - e, z1 + e, u, v}, {x1 + e, y0 - e, z1 + e, u2, v}, {x1 + e, y1 + e, z1 + e, u2, v2},
                {x0 - e, y1 + e, z1 + e, u, v2});
    }
    else
    {  // -Z
        addFace({x1 + e, y0 - e, z0 - e, u2, v}, {x0 - e, y0 - e, z0 - e, u, v}, {x0 - e, y1 + e, z0 - e, u, v2},
                {x1 + e, y1 + e, z0 - e, u2, v2});
    }

    return createMesh(verts, inds, _terrainAtlas);
}

// ============================================================================
//  Меш-билдинг: preview блока для установки
// ============================================================================

ax::Mesh* VoxelTargetVisuals::createPlacePreviewMesh(const VoxelHit& hit)
{
    const int bx = hit.adjX(), by = hit.adjY(), bz = hit.adjZ();
    // Строим грани в виртуальном мире, где выбранный блок уже установлен.
    const ChunkKey chunk = ChunkManager::worldToChunk(Vec3{bx + 0.5f, by + 0.5f, bz + 0.5f});
    auto blockAt = [this, bx, by, bz, chunk](int x, int y, int z) -> BlockId {
        if (x == bx && y == by && z == bz)
            return _previewBlock;
        const Vec3 p{x + 0.5f, y + 0.5f, z + 0.5f};
        const ChunkKey k = ChunkManager::worldToChunk(p);
        if (k.y != chunk.y || (k.x != chunk.x && k.z != chunk.z))
            return BLOCK_AIR;
        return _mgr->getBlockAtWorldPos(p);
    };
    static constexpr int dirs[6][3] = {{1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1}};
    if (_mgr->isVoronoiTerrain() && _previewPS)
    {
        std::vector<voronoi::Vertex> verts;
        ax::IndexArray indices(ax::backend::IndexFormat::U_INT);
        for (int face = 0; face < 6; ++face)
        {
            const auto& d = dirs[face];
            const BlockId neighbor = blockAt(bx + d[0], by + d[1], bz + d[2]);
            if (neighbor != BLOCK_AIR && neighbor != BLOCK_WATER)
                continue;
            const size_t first = verts.size();
            if (!voronoi::buildBlockFace(_mgr->getBiomeConfig(), blockAt, bx, by, bz,
                                         d[0], d[1], d[2], 0.0f, 1.0f, verts, indices))
                continue;
            const auto uv = calculateTileUV(getBlockTileIndex(_previewBlock, face));
            for (size_t i = first; i < verts.size(); ++i)
            {
                auto& v = verts[i];
                v.u = uv[0] + v.u * (uv[2] - uv[0]);
                v.v = uv[1] + v.v * (uv[3] - uv[1]);
                v.tile = static_cast<float>(getBlockTileIndex(_previewBlock, face));
            }
        }
        return verts.empty() ? nullptr : voronoi::createMesh(verts, indices, _terrainAtlas);
    }

    // Ортогональный режим использует сеточные грани и тайл каждой стороны.
    std::vector<ChunkVertex> verts;
    ax::IndexArray indices;
    static constexpr int corners[6][4][3] = {
        {{1,0,0},{1,1,0},{1,1,1},{1,0,1}}, {{0,0,1},{0,1,1},{0,1,0},{0,0,0}},
        {{0,1,1},{1,1,1},{1,1,0},{0,1,0}}, {{0,0,0},{1,0,0},{1,0,1},{0,0,1}},
        {{0,0,1},{1,0,1},{1,1,1},{0,1,1}}, {{1,0,0},{0,0,0},{0,1,0},{1,1,0}}};
    for (int face = 0; face < 6; ++face)
    {
        const auto& d = dirs[face];
        const BlockId neighbor = blockAt(bx + d[0], by + d[1], bz + d[2]);
        if (neighbor != BLOCK_AIR && neighbor != BLOCK_WATER)
            continue;
        const auto uv = calculateTileUV(getBlockTileIndex(_previewBlock, face));
        const auto base = static_cast<uint16_t>(verts.size());
        for (int i = 0; i < 4; ++i)
        {
            const auto& c = corners[face][i];
            verts.push_back({bx + float(c[0]), by + float(c[1]), bz + float(c[2]),
                             i < 2 ? uv[0] : uv[2], (i == 0 || i == 3) ? uv[1] : uv[3]});
        }
        for (int i : {0, 1, 2, 0, 2, 3})
            indices.emplace_back<uint16_t>(base + i);
    }
    return verts.empty() ? nullptr : createMesh(verts, indices, _terrainAtlas);
}

// ============================================================================
//  Обновление рендереров
// ============================================================================

void VoxelTargetVisuals::updateFaceHighlight(const VoxelHit& hit)
{
    // Проверка кэша: если координаты блока и нормаль грани совпадают с прошлым кадром,
    // геометрия не изменилась → пропускаем аллокацию меша и обновление рендерера.
    bool sameBlock = _lastFaceHighlightHit.bx == hit.bx && _lastFaceHighlightHit.by == hit.by &&
                     _lastFaceHighlightHit.bz == hit.bz && _lastFaceHighlightHit.normal == hit.normal;
    if (sameBlock && !_faceHighlightDirty)
        return;

    // Генерируем новую геометрию только при смене целевой грани
    if (auto* mesh = createFaceHighlightMesh(hit))
    {
        // MeshRenderer::clearMeshes() очищает вектор привязанных мешей без удаления самой ноды.
        // Это безопаснее, чем removeFromParent(), и не вызывает пересчёт графа сцены.
        _faceHighlightRenderer->clearMeshes();
        _faceHighlightRenderer->addMesh(mesh);

        // Применяем кэшированный материал ПОСЛЕ добавления меша.
        // Если вызвать setMaterial() до addMesh(), массив _meshes пуст и вызов будет no-op.
        if (_highlightMaterial)
            _faceHighlightRenderer->setMaterial(_highlightMaterial);
        // Шейдер прицела поверх материала (render-state сохраняется, как у чанков).
        // Только для воронои-меша: у сеточного квада (ChunkVertex) нет атрибутов
        // a_texCoord1/2 — он остаётся на встроенном UNLIT.
        if (_highlightPS && _faceMeshIsVoronoi)
            _faceHighlightRenderer->setProgramState(_highlightPS);

        _faceHighlightRenderer->setVisible(true);  // Показываем ноду

        // Axmol::Node::setColor() принимает только RGB (Color3B).
        // Alpha-канал управляется отдельно через setOpacity().
        _faceHighlightRenderer->setColor(ax::Color3B(static_cast<uint8_t>(_faceColor.r * 255),
                                                     static_cast<uint8_t>(_faceColor.g * 255),
                                                     static_cast<uint8_t>(_faceColor.b * 255)));
        _faceHighlightRenderer->setOpacity(static_cast<uint8_t>(_faceColor.a * 255));

        _faceHighlightDirty = false;
        _lastFaceHighlightHit = hit;  // Сохраняем состояние для сравнения в следующем кадре
    }
}

void VoxelTargetVisuals::updatePlacePreview(const VoxelHit& hit)
{
    // Если превью отключено флагом, просто скрываем кэшированную ноду
    if (!_placePreviewVisible)
    {
        _placePreviewRenderer->setVisible(false);
        return;
    }

    const bool same = !_previewDirty && _lastPreviewBlock == _previewBlock &&
                      _lastPreviewHit.bx == hit.bx && _lastPreviewHit.by == hit.by &&
                      _lastPreviewHit.bz == hit.bz && _lastPreviewHit.normal == hit.normal;
    if (same)
    {
        _placePreviewRenderer->setVisible(true);
        return;
    }
    if (auto* mesh = createPlacePreviewMesh(hit))
    {
        _placePreviewRenderer->clearMeshes();  // Безопасная очистка
        _placePreviewRenderer->addMesh(mesh);
        if (_previewMaterial)
        {
            _previewMaterial->setTexture(_terrainAtlas, ax::NTextureData::Usage::Diffuse);
            _placePreviewRenderer->setMaterial(_previewMaterial);
        }
        if (_previewPS && _mgr->isVoronoiTerrain())
            _placePreviewRenderer->setProgramState(_previewPS);
        _placePreviewRenderer->setVisible(true);
        _lastPreviewHit = hit;
        _lastPreviewBlock = _previewBlock;
        _previewDirty = false;

        _placePreviewRenderer->setColor(ax::Color3B(static_cast<uint8_t>(_previewColor.r * 255),
                                                    static_cast<uint8_t>(_previewColor.g * 255),
                                                    static_cast<uint8_t>(_previewColor.b * 255)));
        _placePreviewRenderer->setOpacity(static_cast<uint8_t>(_previewColor.a * 255));
    }
    else
    {
        // Если меш не создан (например, hit стал валидным, но геометрия нулевая), скрываем ноду
        _placePreviewRenderer->setVisible(false);
    }
}

// ============================================================================
//  Скрытие рендереров
// ============================================================================
//
// Раньше эти методы вызывали removeFromParentAndCleanup(true),
// что приводило к полному уничтожению ноды и аллокации новой в следующем кадре.
// Теперь мы просто меняем флаг видимости кэшированной ноды.
void VoxelTargetVisuals::hideFaceHighlight()
{
    if (_faceHighlightRenderer)
        _faceHighlightRenderer->setVisible(false);
}

void VoxelTargetVisuals::hidePlacePreview()
{
    _previewDirty = true;
    if (_placePreviewRenderer)
        _placePreviewRenderer->setVisible(false);
}

void VoxelTargetVisuals::hideAll()
{
    hideFaceHighlight();
    hidePlacePreview();
}

// ============================================================================
//  Действия
// ============================================================================

VoxelTargetVisuals::~VoxelTargetVisuals()
{
    // [MEMORY] Axmol использует ручной подсчёт ссылок.
    // Кэшированные материалы требуют явного release() при уничтожении ноды.
    AX_SAFE_RELEASE_NULL(_highlightMaterial);
    AX_SAFE_RELEASE_NULL(_previewMaterial);
    // ProgramState шейдера прицела — тоже retain'ились в init()
    AX_SAFE_RELEASE_NULL(_highlightPS);
    AX_SAFE_RELEASE_NULL(_previewPS);
}
