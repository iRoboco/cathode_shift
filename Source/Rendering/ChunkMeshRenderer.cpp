#include "ChunkMeshBuilder.h"

// Вход уже упакован воркером как XYZ, UV. Axmol создаёт графические буферы
// в главном потоке; промежуточные массивы позиций, нормалей и UV не нужны.
ax::Mesh* createMesh(const ChunkInterleavedVertices& vertices, const ax::IndexArray& indices, ax::Texture2D* texture)
{
    if (vertices.empty() || indices.empty() || vertices.data.size() % ChunkInterleavedVertices::stride != 0)
        return nullptr;

    static const std::vector<ax::MeshVertexAttrib> attribs = {
        {ax::backend::VertexFormat::FLOAT3, ax::shaderinfos::VertexKey::VERTEX_ATTRIB_POSITION},
        {ax::backend::VertexFormat::FLOAT2, ax::shaderinfos::VertexKey::VERTEX_ATTRIB_TEX_COORD},
    };
    auto* mesh = ax::Mesh::create(vertices.data, ChunkInterleavedVertices::stride, indices, attribs);
    if (mesh && texture)
        mesh->setTexture(texture);
    return mesh;
}

// ============================================================================

/** @name Интеграция с Axmol
 *  Функции создания графических объектов движка
 */
/// @{

ChunkVertexArrays deinterleaveChunkVertices(const std::vector<ChunkVertex>& vertices)
{
    ChunkVertexArrays arrays;
    const size_t vertCount = vertices.size();

    // === Деинтерливинг: разделение атрибутов для Axmol API ===
    arrays.positions.resize(vertCount * 3);      ///< Массив позиций: [x0,y0,z0, x1,y1,z1, ...]
    arrays.normals.resize(vertCount * 3, 0.0f);  ///< Заглушка нормалей (для UNLIT не используется)
    arrays.uvs.resize(vertCount * 2);            ///< Массив UV: [u0,v0, u1,v1, ...]

    for (size_t i = 0; i < vertCount; ++i)
    {
        arrays.positions[i * 3 + 0] = vertices[i].x;
        arrays.positions[i * 3 + 1] = vertices[i].y;
        arrays.positions[i * 3 + 2] = vertices[i].z;

        arrays.normals[i * 3 + 1] = 1.0f;  ///< Заглушка: нормаль "вверх" (не влияет на UNLIT-шейдер)

        arrays.uvs[i * 2 + 0] = vertices[i].u;
        arrays.uvs[i * 2 + 1] = vertices[i].v;
    }

    return arrays;
}

/**
 * @brief Учебная перегрузка с разделением атрибутов перед созданием ax::Mesh.
 *
 * @param vertices Вектор вершин формата ChunkVertex (интерливинг)
 * @param indices Индексный буфер ax::IndexArray (триангуляция)
 * @param texture Указатель на текстуру-атлас для привязки к мешу
 * @return ax::Mesh* Указатель на созданный меш или nullptr при ошибке
 *
 * @details
 * ## Механизм деинтерливинга:
 * Эта перегрузка использует раздельные массивы атрибутов для Mesh::create(),
 * тогда как ChunkVertex хранит данные в интерливинговом формате.
 * Функция выполняет преобразование:
 *
 * @code
 * Вход:  [x0,y0,z0,u0,v0, x1,y1,z1,u1,v1, ...]  (ChunkVertex[])
 * Выход:
 *   positions[] = [x0,y0,z0, x1,y1,z1, ...]     // 3 float на вершину
 *   normals[]   = [0,1,0, 0,1,0, ...]           // заглушка для UNLIT
 *   uvs[]       = [u0,v0, u1,v1, ...]           // 2 float на вершину
 * @endcode
 *
 * ## Что делает ax::Mesh::create():
 * 1. Создаёт VBO (Vertex Buffer Object) и IBO (Index Buffer Object)
 * 2. Рассчитывает AABB (Axis-Aligned Bounding Box) для Frustum Culling
 * 3. Копирует данные в VRAM и подготавливает MeshCommand для рендерера
 *
 * @note Для UNLIT-материалов нормали-заглушки не влияют на визуализацию.
 * Если в будущем потребуется освещение — заменить на расчёт реальных нормалей.
 */
ax::Mesh* createMesh(const std::vector<ChunkVertex>& vertices,
                            const ax::IndexArray& indices,
                            ax::Texture2D* texture)
{
    if (vertices.empty() || indices.empty())
        return nullptr;  ///< Пустые данные — меш не создаётся

    const auto arrays = deinterleaveChunkVertices(vertices);

    // === Сборка меша через Axmol API ===
    // Движок автоматически: создаёт буферы, считает AABB, оптимизирует данные
    auto* mesh = ax::Mesh::create(arrays.positions, arrays.normals, arrays.uvs, indices);

    if (mesh && texture)
    {
        mesh->setTexture(texture);  ///< Прямая привязка диффузной текстуры к мешу
    }

    return mesh;
}

/// @}
// ============================================================================
