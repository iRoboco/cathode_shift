#pragma once

#include "Biome.h"
#include "VoxelData.h"
#include <cstdint>

// ============================================================================
/** @name Режимы фильтрации текстур
 *  @{ */
// ============================================================================

/**
 * @brief Режим фильтрации текстур для воксельного атласа
 */
enum class TextureFilterMode
{
    NEAREST,                 ///< Ближайший сосед, без mipmaps (чёткие пиксели, но дрожат вдали)
    NEAREST_MIPMAP_NEAREST,  ///< NEAREST + mipmaps, ближайший мип-уровень (резко, но возможны «скачки» между уровнями)
    NEAREST_MIPMAP_LINEAR    ///< NEAREST внутри уровня + линейно МЕЖДУ мип-уровнями (резкие тексели, плавная дистанция — против дрожания)
};

/// @} // конец группы "Режимы фильтрации текстур"

/// Параметры мира, определяющие форму террейна и распределение биомов.
struct WorldGenConfig
{
    /// Биомы задают размер областей, ширину смешивания, частоты и сид.
    biome::BiomeConfig biomes{};

    /// false — кубический террейн; true — форма зависит от биома.
    /// Вода и коллизии остаются привязанными к сетке блоков.
    bool voronoiTerrain = true;

    /// Уровень моря активного мира (индекс слоя воды в чанке).
    /// Используется генератором и мешером воды; допустимый диапазон 1..CHUNK_SIZE_Y-2.
    int seaLevel = 38;
};

/// Бюджеты загрузки, фоновых задач и применения результатов.
struct StreamingBudgets
{
    int renderDistance = 8;          ///< Радиус видимости в чанках
    int unloadMargin = 2;            ///< Дополнительный радиус перед выгрузкой
    int workerThreadCount = 2;       ///< Число фоновых потоков
    int maxGenerationsPerFrame = 2;  ///< Макс. готовых чанков за кадр
    int maxUnloadsPerFrame = 4;      ///< Макс. выгрузок за кадр
    int maxQueueSize = 128;          ///< Лимит очереди генерации
    int maxDirtyRebuildsPerFrame = 2;  ///< Лимит перестроений dirty-чанков за кадр
    bool asyncMeshing = true;        ///< Строить меши в фоновых воркерах
    // Каждая задача держит снимок центра и четырёх соседей (~650 КиБ).
    int maxMeshJobsInFlight = 24;    ///< Очередь, работающие задачи и готовые результаты
    int maxMeshAppliesPerFrame = 4;  ///< Лимит создания узлов за кадр
};

/// Настройки визуализации. Пикселизацию можно менять без перестроения мешей.
struct RenderSettings
{
    TextureFilterMode textureFilter = TextureFilterMode::NEAREST_MIPMAP_NEAREST;
    // При true используется шейдер custom/terrain_* и LINEAR_MIPMAP_LINEAR.
    // fwidth-сглаживание сохраняет резкость вблизи и уменьшает дрожание вдали.
    bool pixelArtAA = false;
    /// Процедурный атлас генерируется из textureSeed.
    bool proceduralTextures = true;
    uint32_t textureSeed = 1337;  ///< Сид узора атласа
    bool pixelateTiles = false;  ///< Квантование UV в шейдере
    // 8–16 — жёсткое ретро, 32 — классический вид, 64 — лёгкое огрубление.
    float tilePixelRes = 32.0f;  ///< Число ячеек на сторону тайла, [4, 128]
};

struct WorldSettings
{
    WorldGenConfig world;
    StreamingBudgets streaming;
    RenderSettings render;
};

inline bool isValidWorldSettings(const WorldSettings& cfg) noexcept
{
    const auto& s = cfg.streaming;
    // Размер квадрата видимости вычисляется в int при резервировании кандидатов.
    constexpr int maxRadius = 23169;
    return cfg.world.seaLevel >= 1 && cfg.world.seaLevel <= CHUNK_SIZE_Y - 2 &&
           s.renderDistance > 0 && s.renderDistance <= maxRadius && s.unloadMargin >= 0 &&
           s.unloadMargin <= maxRadius - s.renderDistance && s.workerThreadCount > 0 &&
           s.maxQueueSize > 0 && s.maxGenerationsPerFrame > 0 && s.maxUnloadsPerFrame > 0 &&
           s.maxDirtyRebuildsPerFrame > 0 && s.maxMeshJobsInFlight > 0 && s.maxMeshAppliesPerFrame > 0;
}
