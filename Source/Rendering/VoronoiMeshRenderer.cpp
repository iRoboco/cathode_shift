#include "VoronoiMeshBuilder.h"

namespace voronoi
{
/**
 * @brief Вершинный layout воронои-меша для ax::Mesh::create(vertices, stride, indices, attribs).
 *
 * Желейные параметры (маска дрожания, нагрузка) едут в слоте VERTEX_ATTRIB_TEX_COORD1,
 * материальные (AO, индекс тайла, вес ветра травы) — в VERTEX_ATTRIB_TEX_COORD2.
 * ВАЖНО: axmol биндит атрибуты меша к программе по ИМЕНИ (VertexAttribBinding →
 * shaderinfos::getAttributeName), поэтому в шейдере эти атрибуты обязаны называться
 * ровно a_texCoord1 / a_texCoord2 и лежать на layout(location = TEXCOORD1) и
 * layout(location = 4) соответственно (макроса TEXCOORD2 в axslcc нет — слот 4
 * задан литералом и совпадает с shaderinfos::VertexKey::VERTEX_ATTRIB_TEX_COORD2).
 */
const std::vector<ax::MeshVertexAttrib>& vertexAttribs()
{
    static const std::vector<ax::MeshVertexAttrib> attribs = {
        {ax::backend::VertexFormat::FLOAT3, ax::shaderinfos::VertexKey::VERTEX_ATTRIB_POSITION},
        {ax::backend::VertexFormat::FLOAT3, ax::shaderinfos::VertexKey::VERTEX_ATTRIB_NORMAL},
        {ax::backend::VertexFormat::FLOAT2, ax::shaderinfos::VertexKey::VERTEX_ATTRIB_TEX_COORD},
        {ax::backend::VertexFormat::FLOAT2, ax::shaderinfos::VertexKey::VERTEX_ATTRIB_TEX_COORD1},
        {ax::backend::VertexFormat::FLOAT3, ax::shaderinfos::VertexKey::VERTEX_ATTRIB_TEX_COORD2},
    };
    return attribs;
}

/// Создаёт ax::Mesh из интерливингового буфера (ТОЛЬКО главный поток: аллоцирует GPU-буферы).
/// AABB считает движок по первым трём float вершины (позиции) — наш layout это удовлетворяет.
ax::Mesh* createMeshFromInterleaved(const std::vector<float>& verts,
                                           const ax::IndexArray& indices,
                                           ax::Texture2D* texture)
{
    if (verts.empty() || indices.empty())
        return nullptr;
    auto* mesh = ax::Mesh::create(verts, kVertexStride, indices, vertexAttribs());
    if (mesh && texture)
        mesh->setTexture(texture);
    return mesh;
}

/// Создаёт ax::Mesh с НАСТОЯЩИМИ нормалями и желейными атрибутами
/// (в отличие от createMesh() для кубов — там нормали-заглушки и нет a_texCoord1).
ax::Mesh* createMesh(const std::vector<Vertex>& vertices, const ax::IndexArray& indices, ax::Texture2D* texture)
{
    if (vertices.empty() || indices.empty())
        return nullptr;
    std::vector<float> packed;
    packVertices(vertices, packed);
    return createMeshFromInterleaved(packed, indices, texture);
}

}  // namespace voronoi
