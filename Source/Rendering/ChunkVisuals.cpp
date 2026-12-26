#include "ChunkVisuals.h"
#include "ChunkMeshPipeline.h"
#include "VoronoiMeshBuilder.h"
#include "axmol.h"
#include "WorldSettings.h"
#include "TextureFactory.h"
#include <algorithm>
#include <cmath>

namespace chunkvisual
{
namespace
{
ax::Vec3 worldPosition(const ChunkKey& key)
{
    const auto pos = voxel::chunkToWorld(key);
    return {pos.x, pos.y, pos.z};
}
}

ax::Texture2D* loadTerrainAtlas(const RenderSettings& settings, bool allowFallback)
{
    auto* atlas = settings.proceduralTextures
                      ? texgen::createTerrainAtlas(settings.textureSeed)
                      : ax::Director::getInstance()->getTextureCache()->addImage("textures/terrain_atlas.png");
    if (!atlas && allowFallback)
    {
        AXLOGE("ChunkVisuals: terrain atlas not found, creating 1x1 white fallback");
        auto* image = new ax::Image();
        unsigned char white[] = {255, 255, 255, 255};
        image->initWithRawData(white, sizeof(white), 1, 1, 8);
        atlas = ax::Director::getInstance()->getTextureCache()->addImage(image, "fallback_white");
        image->release();
    }
    return atlas;
}

void applyTextureFilter(ax::Texture2D* atlas, const RenderSettings& settings)
{
    if (!atlas)
        return;

    // Настройка параметров текстуры для пиксельной фильтрации
    ax::Texture2D::TexParams texParams;

    // Режим pixel-art AA: атлас должен быть ЛИНЕЙНЫМ (+ мипы), «резкость»
    // текселей восстанавливает фрагментный шейдер custom/terrain_fs по fwidth.
    if (settings.pixelArtAA)
    {
        texParams.magFilter = ax::backend::SamplerFilter::LINEAR;
        texParams.minFilter = ax::backend::SamplerFilter::LINEAR_MIPMAP_LINEAR;
        if (!atlas->hasMipmaps())
        {
            atlas->generateMipmap();
            AXLOGI("ChunkVisuals: mipmaps generated");
        }
        atlas->setTexParameters(texParams);
        AXLOGI("ChunkVisuals: texture filter = LINEAR_MIPMAP_LINEAR (pixel-art AA shader)");
        return;
    }

    switch (settings.textureFilter)
    {
    case TextureFilterMode::NEAREST:
        texParams.magFilter = ax::backend::SamplerFilter::NEAREST;
        texParams.minFilter = ax::backend::SamplerFilter::NEAREST;
        AXLOGI("ChunkVisuals: texture filter = NEAREST");
        break;

    case TextureFilterMode::NEAREST_MIPMAP_NEAREST:
        texParams.magFilter = ax::backend::SamplerFilter::NEAREST;
        texParams.minFilter = ax::backend::SamplerFilter::NEAREST_MIPMAP_NEAREST;
        // Автоматическая генерация mipmaps при первом использовании
        if (!atlas->hasMipmaps())
        {
            atlas->generateMipmap();
            AXLOGI("ChunkVisuals: mipmaps generated");
        }
        AXLOGI("ChunkVisuals: texture filter = NEAREST_MIPMAP_NEAREST");
        break;

    case TextureFilterMode::NEAREST_MIPMAP_LINEAR:
        // NEAREST внутри мип-уровня (тексели резкие, как пиксель-арт), но ЛИНЕЙНО
        // между двумя ближайшими уровнями — убирает «скачки» мипов при движении
        // камеры (главный источник дрожания дальних кубов), без анизотропии.
        texParams.magFilter = ax::backend::SamplerFilter::NEAREST;
        texParams.minFilter = ax::backend::SamplerFilter::NEAREST_MIPMAP_LINEAR;
        if (!atlas->hasMipmaps())
        {
            atlas->generateMipmap();
            AXLOGI("ChunkVisuals: mipmaps generated");
        }
        AXLOGI("ChunkVisuals: texture filter = NEAREST_MIPMAP_LINEAR");
        break;
    }

    // Применяем параметры к текстуре-атласу
    atlas->setTexParameters(texParams);
}

ax::Node* createTerrainNode(const ChunkKey& key, const ChunkData& data,
                            const ChunkData* neighborX0, const ChunkData* neighborX1,
                            const ChunkData* neighborZ0, const ChunkData* neighborZ1,
                            const WorldSettings& settings, ax::Texture2D* atlas)
{
    // Мешбилдинг
    // Используем ax::IndexArray вместо std::vector<uint16_t>
    // для совместимости с Mesh::create(const IndexArray& indices).
    // Конструктор по умолчанию IndexArray() инициализирует stride=2 (U_SHORT).
    ax::IndexArray inds;
    ax::Mesh* mesh = nullptr;
    if (settings.world.voronoiTerrain)
    {
        // Воронои-меш легко переваливает за 65535 вершин → 32-битные индексы.
        inds = ax::IndexArray(ax::backend::IndexFormat::U_INT);
        std::vector<voronoi::Vertex> vverts;
        if (!voronoi::buildChunkMesh(key, settings.world.biomes, data, neighborX0, neighborX1, neighborZ0, neighborZ1,
                                     vverts, inds))
            AXLOGW("ChunkVisuals: voronoi mesh truncated at {} vertices (chunk {},{},{})", vverts.size(), key.x,
                   key.y, key.z);
        if (vverts.empty())
            return nullptr;
        mesh = voronoi::createMesh(vverts, inds, atlas);
    }
    else
    {
        ChunkInterleavedVertices verts;
        buildChunkMesh(data, neighborX0, neighborX1, neighborZ0, neighborZ1, verts, inds);
        if (verts.empty())
            return nullptr;
        mesh = createMesh(verts, inds, atlas);
    }
    if (!mesh)
        return nullptr;
    return chunkvisual::finishChunkNode(key, mesh, atlas, settings.world.voronoiTerrain, settings.render.pixelArtAA);
}

void ChunkRenderCache::initialize(const RenderSettings& settings)
{
    _atlas = loadTerrainAtlas(settings, true);
    AX_ASSERT(_atlas != nullptr && "Failed to create even fallback texture!");
    applySettings(settings);
}

bool ChunkRenderCache::restoreIfNeeded(const RenderSettings& settings)
{
    if (_atlas && _atlas->getPixelsWide() > 0)
        return false;

    _atlas = loadTerrainAtlas(settings, false);
    applySettings(settings);
    AX_SAFE_RELEASE_NULL(_waterMaterial);
    return _atlas != nullptr;
}

void ChunkRenderCache::release()
{
    AX_SAFE_RELEASE_NULL(_waterMaterial);
    // Атлас принадлежит кэшу текстур Axmol.
    _atlas = nullptr;
}

void ChunkRenderCache::applySettings(const RenderSettings& settings)
{
    applyTextureFilter(_atlas, settings);
}

ax::Node* ChunkRenderCache::createWater(const ChunkKey& key, const ChunkData& data,
                                           const ChunkData* neighborX0, const ChunkData* neighborX1,
                                           const ChunkData* neighborZ0, const ChunkData* neighborZ1,
                                           float maxDist, float fogStartFactor, float fogEndFactor, int tag,
                                           int seaLevel)
{
    return createWaterNode(key, data, neighborX0, neighborX1, neighborZ0, neighborZ1,
                           _atlas, _waterMaterial, maxDist, fogStartFactor, fogEndFactor, tag, seaLevel);
}

// =========================================================================
//  finishChunkNode — нод чанка из готового меша (общая часть sync/async путей)
// =========================================================================
ax::Node* finishChunkNode(const ChunkKey& key, ax::Mesh* mesh, ax::Texture2D* atlas, bool voronoiTerrain, bool pixelArtAA)
{
    //  MeshRenderer — это Node (наследник Node), а НЕ компонент.
    auto* chunkNode = ax::MeshRenderer::create();
    chunkNode->addMesh(mesh);

    //  Используем MeshMaterial::createBuiltInMaterial()
    auto* material = ax::MeshMaterial::createBuiltInMaterial(ax::MeshMaterial::MaterialType::UNLIT, false);
    if (material && atlas)
    {
        material->setTexture(atlas, ax::NTextureData::Usage::Diffuse);
        // Включаем альфа-блендинг для тумана (opacity чанка по дистанции)
        auto& sb = material->getStateBlock();
        sb.setBlend(true);
        sb.setBlendFunc(ax::BlendFunc{ax::backend::BlendFactor::SRC_ALPHA, ax::backend::BlendFactor::ONE_MINUS_SRC_ALPHA});
    }
    chunkNode->setMaterial(material);

    // Кастомный шейдер террейна с antialiased-pixel-art выборкой (поверх базового
    // UNLIT-материала, который несёт render-state и привязку атласа). Программа
    // кэшируется ProgramManager, поэтому вызов на каждый чанк дёшев. Если шейдер
    // не собран (program == nullptr) — остаётся обычный UNLIT.
    // Воронои-террейну всегда нужен свой шейдер (освещение по нормали), независимо от pixelArtAA.
    if (voronoiTerrain || pixelArtAA)
    {
        auto* program = voronoiTerrain
                            ? ax::ProgramManager::getInstance()->loadProgram(
                                  "custom/voronoi_terrain_vs", "custom/voronoi_terrain_fs",
                                  ax::backend::VertexLayoutType::Unspec)
                            : ax::ProgramManager::getInstance()->loadProgram("custom/terrain_vs", "custom/terrain_fs",
                                                                             ax::backend::VertexLayoutType::Unspec);
        if (program)
        {
            auto* ps = new ax::backend::ProgramState(program);
            if (atlas)
                ps->setTexture(ps->getUniformLocation("u_tex0"), 0, atlas->getBackendTexture());
            if (voronoiTerrain)
            {
                // Желейное дрожание считается по мировым координатам (как волны воды):
                // origin чанка задаётся один раз здесь, u_time обновляет GameScene::update().
                ax::Vec3 origin = worldPosition(key);
                auto locOrigin  = ps->getUniformLocation("u_chunkOrigin");
                if (locOrigin)
                    ps->setUniform(locOrigin, &origin, sizeof(ax::Vec3));
            }
            chunkNode->setProgramState(ps);  // заменяет программу, сохраняя state-block
            ps->release();                   // нод удерживает свою ссылку
        }
    }

    chunkNode->setPosition3D(worldPosition(key));
    return chunkNode;
}


ax::Node* createJobNode(const MeshJob& job, ax::Texture2D* atlas, bool voronoiTerrain, bool pixelArtAA)
{
    if (!job.built)
        return nullptr;
    ax::Mesh* mesh = job.voronoi ? voronoi::createMeshFromInterleaved(job.vertices, job.indices, atlas)
                                : createMesh(job.cubeVerts, job.indices, atlas);
    return mesh ? finishChunkNode(job.key, mesh, atlas, voronoiTerrain, pixelArtAA) : nullptr;
}
// =========================================================================
//  getOrCreateWaterMaterial — общий render-state-материал для всей воды
// =========================================================================
//  Создаётся лениво один раз и retain'ится. Несёт только blend/depth/cull и
//  привязку атласа к u_tex0; программу водного шейдера каждый нод ставит сам
//  через setProgramState (нужен per-node u_chunkOrigin). Шаринг безопасен —
//  Mesh::setProgramState копирует state-block в свой материал, не меняя общий.
//  Освобождается в shutdown() и сбрасывается при потере контекста в resume().
static ax::MeshMaterial* getOrCreateWaterMaterial(ax::Texture2D* atlas, ax::MeshMaterial*& material)
{
    if (material)
        return material;

    auto* mat = ax::MeshMaterial::createBuiltInMaterial(ax::MeshMaterial::MaterialType::UNLIT, false);
    if (!mat)
        return nullptr;

    if (atlas)
        mat->setTexture(atlas, ax::NTextureData::Usage::Diffuse);

    ax::BlendFunc blend{};
    blend.src = ax::backend::BlendFactor::SRC_ALPHA;
    blend.dst = ax::backend::BlendFactor::ONE_MINUS_SRC_ALPHA;
    mat->getStateBlock().setBlendFunc(blend);
    mat->getStateBlock().setDepthWrite(false);
    mat->getStateBlock().setDepthTest(true);
    mat->getStateBlock().setCullFace(false);
    mat->getStateBlock().setCullFaceSide(ax::CullFaceSide::BACK);

    mat->retain();
    material = mat;
    return material;
}

// =========================================================================
//  buildWaterVisualNode
// =========================================================================
ax::Node* createWaterNode(const ChunkKey& key, const ChunkData& data,
                          const ChunkData* neighborX0, const ChunkData* neighborX1,
                          const ChunkData* neighborZ0, const ChunkData* neighborZ1,
                          ax::Texture2D* atlas, ax::MeshMaterial*& material,
                          float maxDist, float fogStartFactor, float fogEndFactor, int tag, int seaLevel)
{
    // === Генерация геометрии воды ===
    ChunkInterleavedVertices verts;
    ax::IndexArray inds;
    buildWaterMesh(data, neighborX0, neighborX1, neighborZ0, neighborZ1, verts, inds, seaLevel);
    if (verts.empty())
        return nullptr;  // Вода отсутствует → оптимизация

    ax::Mesh* mesh = createMesh(verts, inds, atlas);
    if (!mesh)
        return nullptr;

    // === Создание рендерера ===
    auto* node = ax::MeshRenderer::create();
    node->addMesh(mesh);

    // --- 1. Базовый материал даёт корректный render-state (blend / depth / cull) ---
    // ОБЩИЙ на все водные чанки: Mesh::setProgramState ниже лишь КОПИРУЕТ его
    // state-block в свой per-node материал и не мутирует общий, поэтому шаринг
    // безопасен. Это убирает дорогой createBuiltInMaterial(UNLIT) на каждый чанк
    // (его всё равно тут же заменял setProgramState) — фикс просадки генерации.
    auto* mat = getOrCreateWaterMaterial(atlas, material);
    if (!mat)
        return nullptr;
    node->setMaterial(mat);

    // --- 2. Кастомный водный шейдер поверх базового материала ---
    auto* program = ax::ProgramManager::getInstance()->loadProgram("custom/water_vs", "custom/water_fs",
                                                                   ax::backend::VertexLayoutType::Unspec);
    if (program)
    {
        auto* ps = new ax::backend::ProgramState(program);

        // Статические uniform'ы (на весь срок жизни нода):
        ax::Vec3 origin = worldPosition(key);  // мировой угол чанка
        ax::Vec3 sunDir = ax::Vec3(0.07f, -0.8f, 0.49f);
        sunDir.normalize();  // ОТ солнца К сцене

        // Параметры тумана — соответствуют updateChunkFog()
        ax::Vec3 fogColor(0.55f, 0.78f, 0.95f);  // цвет неба
        float fogStart = maxDist * fogStartFactor;
        float fogEnd   = maxDist * fogEndFactor;

        auto locOrigin  = ps->getUniformLocation("u_chunkOrigin");
        auto locLight   = ps->getUniformLocation("u_lightDir");
        auto locFogClr  = ps->getUniformLocation("u_fogColor");
        auto locFogSt   = ps->getUniformLocation("u_fogStart");
        auto locFogEnd  = ps->getUniformLocation("u_fogEnd");
        ps->setUniform(locOrigin, &origin, sizeof(ax::Vec3));
        ps->setUniform(locLight, &sunDir, sizeof(ax::Vec3));
        ps->setUniform(locFogClr, &fogColor, sizeof(ax::Vec3));
        ps->setUniform(locFogSt, &fogStart, sizeof(float));
        ps->setUniform(locFogEnd, &fogEnd, sizeof(float));

        // Атлас в слот u_tex0 (на случай если материал не пробросит текстуру)
        if (atlas)
            ps->setTexture(ps->getUniformLocation("u_tex0"), 0, atlas->getBackendTexture());

        node->setProgramState(ps);  // заменяет программу, сохраняя state-block
        ps->release();              // нод удерживает свою ссылку
    }
    // Если program == nullptr (шейдер не собран) — остаётся базовый UNLIT-материал.

    node->setColor(ax::Color3B(40, 120, 200));
    node->setOpacity(178);
    node->setPosition3D(worldPosition(key));
    node->setTag(tag);
    return node;
}

}  // namespace chunkvisual
