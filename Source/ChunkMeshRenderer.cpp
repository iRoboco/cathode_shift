#include "ChunkMeshBuilder.h"

// ============================================================================

/** @name Интеграция с Axmol
 *  Функции создания графических объектов движка
 */
/// @{

/**
 * @brief Создаёт объект ax::Mesh из сырых вершин и индексов.
 *
 * @param vertices Вектор вершин формата ChunkVertex (интерливинг)
 * @param indices Индексный буфер ax::IndexArray (триангуляция)
 * @param texture Указатель на текстуру-атлас для привязки к мешу
 * @return ax::Mesh* Указатель на созданный меш или nullptr при ошибке
 *
 * @details
 * ## Механизм деинтерливинга:
 * Axmol API требует раздельные массивы атрибутов для Mesh::create(),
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

    const size_t vertCount = vertices.size();

    // === Деинтерливинг: разделение атрибутов для Axmol API ===
    std::vector<float> positions(vertCount * 3);      ///< Массив позиций: [x0,y0,z0, x1,y1,z1, ...]
    std::vector<float> normals(vertCount * 3, 0.0f);  ///< Заглушка нормалей (для UNLIT не используется)
    std::vector<float> uvs(vertCount * 2);            ///< Массив UV: [u0,v0, u1,v1, ...]

    for (size_t i = 0; i < vertCount; ++i)
    {
        positions[i * 3 + 0] = vertices[i].x;
        positions[i * 3 + 1] = vertices[i].y;
        positions[i * 3 + 2] = vertices[i].z;

        normals[i * 3 + 1] = 1.0f;  ///< Заглушка: нормаль "вверх" (не влияет на UNLIT-шейдер)

        uvs[i * 2 + 0] = vertices[i].u;
        uvs[i * 2 + 1] = vertices[i].v;
    }

    // === Сборка меша через Axmol API ===
    // Движок автоматически: создаёт буферы, считает AABB, оптимизирует данные
    auto* mesh = ax::Mesh::create(positions, normals, uvs, indices);

    if (mesh && texture)
    {
        mesh->setTexture(texture);  ///< Прямая привязка диффузной текстуры к мешу
    }

    return mesh;
}

/// @}
// ============================================================================
