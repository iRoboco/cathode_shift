#pragma once

#include <cstddef>
#include <cstdint>
#include <cmath>
#include <vector>

// Базовые данные воксельного мира. Не требуют контекста Axmol.

/**
 * @brief Уникальный идентификатор чанка по его координатам в сетке мира
 *
 * Используется как ключ в хеш-таблицах для быстрого доступа к данным чанка.
 * Координаты (x, y, z) представляют индекс чанка в глобальной сетке,
 * а не мировые координаты в единицах игры.
 */
struct ChunkKey
{
    int32_t x, y, z;  ///< Координаты чанка в сетке мира

    /// @brief Сравнение на равенство для использования в контейнерах
    bool operator==(const ChunkKey& o) const noexcept { return x == o.x && y == o.y && z == o.z; }

    /// @brief Сравнение на неравенство (инверсия operator==)
    bool operator!=(const ChunkKey& o) const noexcept { return !(*this == o); }

    /**
     * @brief Функтор хеширования для использования в std::unordered_map
     *
     * Реализует FNV-1a 64-bit алгоритм с побайтовым смешиванием координат.
     * Обеспечивает равномерное распределение хешей для пространственных данных,
     * минимизируя коллизии при последовательных координатах чанков.
     */
    struct Hash
    {
        size_t operator()(const ChunkKey& k) const noexcept
        {
            // FNV-1a 64-bit → size_t. Быстрый и устойчивый к коллизиям хеш для координат
            uint64_t h = 14695981039346656037ULL;
            auto mix   = [&](int32_t v) {
                uint64_t u = static_cast<uint64_t>(static_cast<uint32_t>(v));
                for (int i = 0; i < 4; ++i)
                {
                    h ^= (u >> (i * 8)) & 0xFF;
                    h *= 1099511628211ULL;
                }
            };
            mix(k.x);
            mix(k.y);
            mix(k.z);
            return static_cast<size_t>(h);
        }
    };
};

/// @brief Идентификатор блока — компактное хранение типа вокселя
using BlockId = uint16_t;

static constexpr BlockId BLOCK_AIR   = 0;  ///< Пустой блок (воздух)
static constexpr BlockId BLOCK_GRASS = 1;  ///< Блок травы (верхний слой земли)
static constexpr BlockId BLOCK_STONE = 2;  ///< Каменный блок
static constexpr BlockId BLOCK_DIRT  = 3;  ///< Блок земли
static constexpr BlockId BLOCK_WATER = 4;  ///< Блок воды

// --- Расширенные материалы (процедурный атлас, TextureFactory.h) ---
static constexpr BlockId BLOCK_SAND        = 5;   ///< Песок (пляжи и дно у воды)
static constexpr BlockId BLOCK_GRAVEL      = 6;   ///< Гравий (пятна на суше, жилы в глубине)
static constexpr BlockId BLOCK_COAL_ORE    = 7;   ///< Угольная руда (любая глубина)
static constexpr BlockId BLOCK_IRON_ORE    = 8;   ///< Железная руда (y <= 40)
static constexpr BlockId BLOCK_GOLD_ORE    = 9;   ///< Золотая руда (y <= 24)
static constexpr BlockId BLOCK_CRYSTAL_ORE = 10;  ///< Кристаллическая руда (y <= 16)
static constexpr BlockId BLOCK_SNOW        = 11;  ///< Снег (снежные регионы мира, см. WorldConfig.h)

/// @brief Утилита: прозрачный ли блок (воздух или вода)
inline bool isTransparent(BlockId id)
{
    return id == BLOCK_AIR || id == BLOCK_WATER;
}

/// @name Размеры чанка в блоках
/// @{
static constexpr int CHUNK_SIZE_X = 16;   ///< Ширина чанка по оси X
static constexpr int CHUNK_SIZE_Y = 256;  ///< Высота чанка по оси Y (вертикаль)
static constexpr int CHUNK_SIZE_Z = 16;   ///< Глубина чанка по оси Z
/// @}

// ============================================================================
/** @name Данные чанка
 *  @{ */
// ============================================================================

/**
 * @brief Контейнер воксельных данных одного чанка
 *
 * Хранит линейный массив блоков размером CHUNK_SIZE_X * CHUNK_SIZE_Y * CHUNK_SIZE_Z.
 * Использует Y-major layout для оптимизации кэш-локальности при проходе по высоте.
 *
 * @par Память: ~128 КБ на чанк (65536 блоков × 2 байта)
 * @par Индексация: ly + lx * CHUNK_SIZE_Y + lz * CHUNK_SIZE_X * CHUNK_SIZE_Y
 */
class ChunkData
{
public:
    /// @brief Конструктор с инициализацией массива блоков значением BLOCK_AIR
    explicit ChunkData(const ChunkKey& key) : _key(key)
    {
        _blocks.resize(CHUNK_SIZE_X * CHUNK_SIZE_Y * CHUNK_SIZE_Z, BLOCK_AIR);
    }

    /// @brief Получение ключа чанка (константная ссылка)
    const ChunkKey& getKey() const noexcept { return _key; }

    /**
     * @brief Чтение типа блока по локальным координатам
     * @param lx Локальная координата X [0; CHUNK_SIZE_X)
     * @param ly Локальная координата Y [0; CHUNK_SIZE_Y)
     * @param lz Локальная координата Z [0; CHUNK_SIZE_Z)
     * @return BlockId типа блока или BLOCK_AIR при выходе за границы
     */
    BlockId getBlock(int lx, int ly, int lz) const noexcept
    {
        return contains(lx, ly, lz) ? _blocks[index(lx, ly, lz)] : BLOCK_AIR;
    }

    /**
     * @brief Запись типа блока по локальным координатам
     * @param lx Локальная координата X [0; CHUNK_SIZE_X)
     * @param ly Локальная координата Y [0; CHUNK_SIZE_Y)
     * @param lz Локальная координата Z [0; CHUNK_SIZE_Z)
     * @param id Идентификатор блока для записи
     */
    void setBlock(int lx, int ly, int lz, BlockId id) noexcept
    {
        if (!contains(lx, ly, lz))
            return;
        _blocks[index(lx, ly, lz)] = id;
        // Отслеживаем самый высокий непустой блок (включая воду) для обрезки циклов
        // мешинга по Y. Это консервативная верхняя граница: при удалении блока
        // (id == BLOCK_AIR) значение не уменьшаем — максимум худшем случае чуть выше
        // реального, что безопасно (лишь немного лишних итераций, без пропуска геометрии).
        if (id != BLOCK_AIR && ly > _maxFilledY)
            _maxFilledY = ly;
    }

    /// @brief Верхняя граница высоты непустых блоков, -1 если блоков ещё не было.
    /// @note После удаления верхних блоков граница может оставаться завышенной.
    /// @note Включает воду — используется для общей обрезки циклов мешинга по высоте.
    int maxFilledY() const noexcept { return _maxFilledY; }

    /// @brief Быстрая проверка, гарантированно ли чанк пуст.
    /// @note После удаления блоков может вернуть false для пустого чанка.
    /// @note O(1): опирается на отслеживаемый _maxFilledY вместо прохода по всем блокам.
    bool isAllAir() const noexcept { return _maxFilledY < 0; }

    /// @brief Доступ к массиву блоков только для чтения.
    const std::vector<BlockId>& rawBlocks() const noexcept { return _blocks; }

private:
    /// @brief Проверка локальных координат перед доступом к массиву.
    static bool contains(int x, int y, int z) noexcept
    {
        return x >= 0 && x < CHUNK_SIZE_X && y >= 0 && y < CHUNK_SIZE_Y && z >= 0 && z < CHUNK_SIZE_Z;
    }

    /**
     * @brief Расчёт линейного индекса в массиве блоков
     * @par Формула: ly + lx * CHUNK_SIZE_Y + lz * CHUNK_SIZE_X * CHUNK_SIZE_Y
     * @note Y-major layout: изменение Y даёт последовательный доступ к памяти
     */
    static size_t index(int lx, int ly, int lz) noexcept
    {
        // Индексация Y-major (ly меняется быстрее всего)
        return static_cast<size_t>(ly + lx * CHUNK_SIZE_Y + lz * CHUNK_SIZE_X * CHUNK_SIZE_Y);
    }

    ChunkKey _key;                 ///< Ключ чанка для идентификации
    std::vector<BlockId> _blocks;  ///< Линейный массив воксельных данных
    int _maxFilledY = -1;          ///< Самый высокий непустой блок (для обрезки мешинга по Y)
};

/// @} // конец группы "Данные чанка"

// Преобразования между сеткой чанков и мировыми координатами.
namespace voxel
{
struct WorldPosition
{
    float x, y, z;
};

inline WorldPosition chunkToWorld(const ChunkKey& key) noexcept
{
    return {static_cast<float>(key.x) * CHUNK_SIZE_X, static_cast<float>(key.y) * CHUNK_SIZE_Y,
            static_cast<float>(key.z) * CHUNK_SIZE_Z};
}

/// @brief Использует floor, чтобы отрицательные координаты попадали в правильный чанк.
inline ChunkKey worldToChunk(const WorldPosition& pos) noexcept
{
    return {static_cast<int32_t>(std::floor(pos.x / CHUNK_SIZE_X)),
            static_cast<int32_t>(std::floor(pos.y / CHUNK_SIZE_Y)),
            static_cast<int32_t>(std::floor(pos.z / CHUNK_SIZE_Z))};
}
}  // namespace voxel
