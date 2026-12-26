#pragma once
#include "VoxelData.h"     // BlockId, ChunkData, CHUNK_SIZE_*, BLOCK_*
#include "WorldConfig.h"   // worldcfg::WorldDef — профиль мира, регионы
#include "PerlinNoise.hpp" // siv::PerlinNoise

#include <algorithm>
#include <array>

/**
 * @file WorldGenerator.h
 * @brief Генерация ландшафта чанка по профилю активного мира (WorldConfig.h).
 *
 * Все параметры — из worldcfg::WorldDef: сиды шумов производны от world.seed,
 * рельеф/материалы/руды/уровень моря настраиваются в worlds.json. МАКРО-регионы
 * мира (кольца от спавна, широтные полосы): ВЫСОТА колонки = Σ вес_i · высота_i
 * (columnHeight — у каждого региона свои частоты/октавы, смешиваются результаты,
 * а не параметры шума → переходы без швов); материалы — от доминирующего региона.
 *
 * Слои мира (сверху вниз):
 *   • Поверхность: каменные выступы → песчаное дно/пляжи у воды → гравийные
 *     пятна → земляная кора → основной блок (трава / снег / ...).
 *   • Подповерхность (subDepth блоков): продолжает материал поверхности.
 *   • Глубина: камень с жилами по списку OreRule палитры.
 *
 * ⚠️ world.seaLevel прокидывается в ChunkManager::Config::seaLevel (вода меша).
 */
namespace worldgen
{

constexpr int SEA_LEVEL = 38;  ///< Уровень моря мира classic (прежнее значение)

/// Стандартный набор руд (прежнее поведение), если палитра мира не задаёт свой.
inline const std::vector<worldcfg::OreRule>& defaultOres()
{
    static const std::vector<worldcfg::OreRule> ores = {
        {BLOCK_GRAVEL, 255, 0.84f, 0.14f, 2, true},      // гравийные жилы на любой глубине
        {BLOCK_COAL_ORE, 60, 0.80f, 0.14f, 2, true},     // уголь
        {BLOCK_IRON_ORE, 40, 0.82f, 0.14f, 2, true},     // железо
        {BLOCK_GOLD_ORE, 24, 0.85f, 0.14f, 2, true},     // золото
        {BLOCK_CRYSTAL_ORE, 16, 0.87f, 0.14f, 2, true},  // кристалл
    };
    return ores;
}

// ============================================================================
//  Сиды шумов
//
//  Смещения отсчитываются от world.seed. Они подобраны так, чтобы мир classic
//  (seed = 42, см. worldcfg::classicWorldDef) давал ПРЕЖНИЕ абсолютные сиды
//  генератора: камень 137, земля 271, песок 311, гравий 397, жилы
//  401/503/509/521/541, — поэтому classic воспроизводит мир до WorldConfig
//  блок в блок. Для любого другого мира шумы расходятся вместе с сидом.
// ============================================================================

constexpr uint32_t kClassicSeed      = 42u;
constexpr uint32_t kHillsSeedOffset  = 613u;
constexpr uint32_t kLakeSeedOffset   = 719u;
constexpr uint32_t kRockSeedOffset   = 137u - kClassicSeed;
constexpr uint32_t kDirtSeedOffset   = 271u - kClassicSeed;
constexpr uint32_t kSandSeedOffset   = 311u - kClassicSeed;
constexpr uint32_t kGravelSeedOffset = 397u - kClassicSeed;

/// Сиды 3D-шумов жил (до 8 правил руд; лишние правила делят последний шум).
constexpr std::array<uint32_t, 8> kOreSeedOffsets = {
    401u - kClassicSeed, 503u - kClassicSeed, 509u - kClassicSeed, 521u - kClassicSeed,
    541u - kClassicSeed, 557u - kClassicSeed, 569u - kClassicSeed, 571u - kClassicSeed,
};

// ============================================================================
//  Высота рельефа: смешиваем ВЫСОТЫ регионов, а не их параметры
// ============================================================================

/// Шумы, определяющие высоту поверхности (производны от сида мира).
struct TerrainNoise
{
    siv::PerlinNoise perlin;  ///< рельеф + крупный «биомный» сдвиг
    siv::PerlinNoise hills;   ///< бугорки равнин
    siv::PerlinNoise lake;    ///< озёрные котловины
    explicit TerrainNoise(uint32_t seed)
        : perlin(seed), hills(seed + kHillsSeedOffset), lake(seed + kLakeSeedOffset)
    {}
};

/// Высота (float) по ОДНОМУ профилю рельефа — со своими частотой/октавами/порогами.
inline float profileHeight(const TerrainNoise& tn, const worldcfg::TerrainProfile& tp, float wx, float wz,
                           bool lakesAllowed)
{
    const float terrain =
        tn.perlin.octave2D_01(wx * tp.terrainFreq, wz * tp.terrainFreq, tp.octaves) * tp.amplitude;
    const float macro =
        tn.perlin.octave2D_01(wx * tp.macroFreq, wz * tp.macroFreq, tp.macroOctaves) * tp.macroOffset + tp.macroShift;
    float h = terrain + macro + tp.baseHeight;

    // Бугорки (равнины): пороговый шум добавляет локальные холмики.
    if (tp.hills.amplitude > 0.0f)
    {
        const float hn = tn.hills.octave2D_01(wx * tp.hills.freq, wz * tp.hills.freq, 3);
        if (hn > tp.hills.threshold)
            h += (hn - tp.hills.threshold) / (1.0f - tp.hills.threshold) * tp.hills.amplitude;
    }

    // Озёра: редкие котловины ниже уровня моря.
    if (tp.lakes.enabled && lakesAllowed)
    {
        const float ln = tn.lake.octave2D_01(wx * tp.lakes.freq, wz * tp.lakes.freq, 3);
        if (ln > tp.lakes.threshold)
            h -= (ln - tp.lakes.threshold) / (1.0f - tp.lakes.threshold) * tp.lakes.depth;
    }
    return h;
}

/// Высота колонки = Σ вес_i · высота_i по профилям с ненулевым весом (база + регионы).
/// Это непрерывная функция позиции: на границах регионов нет обрывов, даже если у
/// регионов разные terrainFreq/octaves/пороги (смешивать параметры шума нельзя:
/// при смене частоты значение шума в точке меняется скачком).
inline float columnHeight(const TerrainNoise& tn, const worldcfg::WorldDef& world,
                          const worldcfg::WorldDef::ColumnWeights& col, float wx, float wz, bool lakesAllowed)
{
    float h = 0.0f;
    if (col.baseW > 0.0f)
        h += col.baseW * profileHeight(tn, world.terrain, wx, wz, lakesAllowed);
    for (int i = 0; i < col.n; ++i)
        if (col.w[i] > 0.0f)
            h += col.w[i] * profileHeight(tn, world.regions[i].terrain, wx, wz, lakesAllowed);
    return h;
}

/// Y верхнего блока поверхности в колонке (wx, wz) — ровно то, что строит generate().
inline int surfaceHeight(const TerrainNoise& tn, const worldcfg::WorldDef& world, double wx, double wz)
{
    const bool lakes = world.waterEnabled && world.seaLevel >= 0;
    const auto col   = world.sampleColumn(wx, wz);
    const float h    = columnHeight(tn, world, col, static_cast<float>(wx), static_cast<float>(wz), lakes);
    return std::clamp(static_cast<int>(h), 1, CHUNK_SIZE_Y - 2);
}

inline int surfaceHeight(const worldcfg::WorldDef& world, double wx, double wz)
{
    const TerrainNoise tn(world.seed);
    return surfaceHeight(tn, world, wx, wz);
}

/// Y, на котором ставим ноги игрока на спавне мира: над ВЫШЕЙ поверхностью из
/// 3×3 колонок вокруг спавна (капсула шире одной колонки) и не ниже воды.
inline float spawnHeight(const worldcfg::WorldDef& world)
{
    const TerrainNoise tn(world.seed);
    int top = 0;
    for (int dz = -1; dz <= 1; ++dz)
        for (int dx = -1; dx <= 1; ++dx)
            top = std::max(top, surfaceHeight(tn, world, world.spawnX + dx, world.spawnZ + dz));
    if (world.waterEnabled)
        top = std::max(top, world.seaLevel);
    // +1: верх блока; +2: небольшой зазор, чтобы игрок мягко опустился на землю.
    return static_cast<float>(std::min(top + 1 + 2, CHUNK_SIZE_Y - 2));
}

/**
 * @brief Заполняет чанк блоками по профилю мира. Детерминированно по мировым
 *        координатам и world.seed (чистая функция — безопасно в воркерах).
 */
inline void generate(ChunkData& chunk, const worldcfg::WorldDef& world)
{
    const ChunkKey& key = chunk.getKey();
    auto basePos        = voxel::chunkToWorld(key);
    const int seaLevel  = world.waterEnabled ? world.seaLevel : -1;

    // Сиды шумов производны от сида мира — у каждого мира свой рельеф.
    // Пересоздание PerlinNoise — это лишь тасование таблицы 256 байт, дёшево
    // на фоне генерации чанка.
    const TerrainNoise terrainNoise(world.seed);                    // рельеф, бугры, озёра
    siv::PerlinNoise rockNoise(world.seed + kRockSeedOffset);       // каменные выступы
    siv::PerlinNoise dirtNoise(world.seed + kDirtSeedOffset);       // земляная кора
    siv::PerlinNoise sandNoise(world.seed + kSandSeedOffset);       // пляжи и песчаное дно
    siv::PerlinNoise gravelNoise(world.seed + kGravelSeedOffset);   // гравийные пятна
    std::array<siv::PerlinNoise, 8> ore3D = {
        siv::PerlinNoise(world.seed + kOreSeedOffsets[0]), siv::PerlinNoise(world.seed + kOreSeedOffsets[1]),
        siv::PerlinNoise(world.seed + kOreSeedOffsets[2]), siv::PerlinNoise(world.seed + kOreSeedOffsets[3]),
        siv::PerlinNoise(world.seed + kOreSeedOffsets[4]), siv::PerlinNoise(world.seed + kOreSeedOffsets[5]),
        siv::PerlinNoise(world.seed + kOreSeedOffsets[6]), siv::PerlinNoise(world.seed + kOreSeedOffsets[7]),
    };

    for (int x = 0; x < CHUNK_SIZE_X; ++x)
        for (int z = 0; z < CHUNK_SIZE_Z; ++z)
        {
            const float wx = basePos.x + x;
            const float wz = basePos.z + z;

            // --- МАКРО: веса регионов колонки (считаются один раз) ---
            const auto col                             = world.sampleColumn(wx, wz);
            const worldcfg::MaterialPalette& mp        = world.materialsOf(col);
            const std::vector<worldcfg::OreRule>& ores = mp.ores.empty() ? defaultOres() : mp.ores;

            // --- Рельеф: высоты регионов смешиваются по весам (без швов) ---
            const float h = columnHeight(terrainNoise, world, col, wx, wz, seaLevel >= 0);

            const int surfaceY = std::clamp(static_cast<int>(h), 1, CHUNK_SIZE_Y - 2);

            const float rockVal   = rockNoise.octave2D_01(wx * mp.rockFreq, wz * mp.rockFreq, 3);
            const float dirtVal   = dirtNoise.octave2D_01(wx * mp.dirtFreq, wz * mp.dirtFreq, 2);
            const float sandVal   = sandNoise.octave2D_01(wx * mp.sandFreq, wz * mp.sandFreq, 2);
            const float gravelVal = gravelNoise.octave2D_01(wx * mp.gravelFreq, wz * mp.gravelFreq, 2);

            // --- Блок поверхности ---
            // Приоритет: Камень → Песок у воды → Дно → Гравий → Земляная кора → Основной.
            // Основной блок (трава/снег) не генерируется ниже уровня моря.
            BlockId surfaceBlock;
            if (rockVal > mp.rockThreshold)
                surfaceBlock = mp.surfaceRock;
            else if (surfaceY <= seaLevel + 2 && sandVal > mp.sandThreshold)
                surfaceBlock = mp.surfaceBeach;
            else if (surfaceY < seaLevel)
                surfaceBlock = mp.surfaceUnderwater;
            else if (gravelVal > mp.gravelThreshold)
                surfaceBlock = mp.surfaceGravel;
            else if (dirtVal > mp.dirtThreshold)
                surfaceBlock = mp.surfaceCrust;
            else
                surfaceBlock = mp.surfacePrimary;

            // Подповерхность продолжает материал верха (песок под пляжем и т.п.)
            BlockId subBlock = mp.subSurface;
            if (surfaceBlock == mp.surfaceBeach)
                subBlock = mp.surfaceBeach;
            else if (surfaceBlock == mp.surfaceGravel)
                subBlock = mp.surfaceGravel;

            for (int y = 0; y <= surfaceY; ++y)
            {
                BlockId block;
                if (y == surfaceY)
                {
                    block = surfaceBlock;
                }
                else if (y > surfaceY - mp.subDepth)
                {
                    block = subBlock;
                }
                else
                {
                    block = BLOCK_STONE;  // глубинный камень

                    // Жилы и руды — по списку OreRule палитры мира/региона.
                    for (size_t i = 0; i < ores.size(); ++i)
                    {
                        const worldcfg::OreRule& r = ores[i];
                        if (!r.enabled || y > r.maxY)
                            continue;
                        siv::PerlinNoise& n3 = ore3D[std::min(i, ore3D.size() - 1)];
                        if (n3.octave3D_01(wx * r.freq, y * r.freq, wz * r.freq, r.octaves) > r.threshold)
                        {
                            block = r.block;
                            break;  // первое сработавшее правило выигрывает (порядок = приоритет)
                        }
                    }
                }

                chunk.setBlock(x, y, z, block);
            }

            // Вода от поверхности террейна до уровня моря мира
            if (seaLevel >= 0 && surfaceY < seaLevel)
            {
                for (int y = surfaceY + 1; y <= seaLevel; ++y)
                    chunk.setBlock(x, y, z, BLOCK_WATER);
            }
        }
}

/// Обратная совместимость: генерация мира classic (прежнее поведение генератора).
inline void generate(ChunkData& chunk)
{
    static const worldcfg::WorldDef classic = worldcfg::classicWorldDef();
    generate(chunk, classic);
}

}  // namespace worldgen
