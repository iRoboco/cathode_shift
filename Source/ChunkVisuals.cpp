#include "ChunkVisuals.h"
#include "ChunkMeshPipeline.h"
#include "VoronoiMeshBuilder.h"
#include "axmol.h"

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
}  // namespace chunkvisual
