#include "doctest.h"
#include "WorldConfig.h"
#include "WorldGenerator.h"
#include "ChunkMeshBuilder.h"
#include "TextureFactory.h"
#include "WorldSettings.h"
#include <cmath>
#include <fstream>
#include <map>
#include <sstream>
#include <string>

namespace
{

std::string readWorldsJson()
{
    std::ifstream f(std::string(CATHODE_SOURCE_DIR) + "/Content/config/worlds.json");
    std::ostringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

worldcfg::WorldCatalog loadCatalog()
{
    worldcfg::WorldCatalog catalog;
    const std::string json = readWorldsJson();
    REQUIRE_FALSE(json.empty());
    REQUIRE(catalog.loadFromString(json));
    return catalog;
}

std::map<BlockId, int> histogram(const ChunkData& c)
{
    std::map<BlockId, int> h;
    for (int z = 0; z < CHUNK_SIZE_Z; ++z)
        for (int y = 0; y < CHUNK_SIZE_Y; ++y)
            for (int x = 0; x < CHUNK_SIZE_X; ++x)
                ++h[c.getBlock(x, y, z)];
    return h;
}

int topSolid(const worldcfg::WorldDef& w, int wx, int wz)
{
    const int cx = static_cast<int>(std::floor(wx / 16.0));
    const int cz = static_cast<int>(std::floor(wz / 16.0));
    ChunkData c({cx, 0, cz});
    worldgen::generate(c, w);
    int y = CHUNK_SIZE_Y - 1;
    while (y > 0 && (c.getBlock(wx - cx * 16, y, wz - cz * 16) == BLOCK_AIR ||
                     c.getBlock(wx - cx * 16, y, wz - cz * 16) == BLOCK_WATER))
        --y;
    return y;
}

/// Прежний генератор (до WorldConfig) — эталон для проверки пресета classic.
void generateLegacyReference(ChunkData& chunk)
{
    const ChunkKey& key = chunk.getKey();
    auto basePos        = voxel::chunkToWorld(key);
    constexpr int SEA_LEVEL = 38;

    siv::PerlinNoise perlin(42);
    siv::PerlinNoise rockNoise(137);
    siv::PerlinNoise dirtNoise(271);
    siv::PerlinNoise sandNoise(311);
    siv::PerlinNoise gravelNoise(397);
    siv::PerlinNoise gravel3D(401);
    siv::PerlinNoise coal3D(503);
    siv::PerlinNoise iron3D(509);
    siv::PerlinNoise gold3D(521);
    siv::PerlinNoise crystal3D(541);

    for (int x = 0; x < CHUNK_SIZE_X; ++x)
        for (int z = 0; z < CHUNK_SIZE_Z; ++z)
        {
            const float wx = basePos.x + x;
            const float wz = basePos.z + z;

            const float terrain = perlin.octave2D_01(wx * 0.02f, wz * 0.02f, 6) * 40.0f;
            const float biome   = perlin.octave2D_01(wx * 0.005f, wz * 0.005f, 4) * 15.0f - 5.0f;
            const int surfaceY  = std::clamp(static_cast<int>(terrain + biome + 30), 1, CHUNK_SIZE_Y - 2);

            const float rockVal   = rockNoise.octave2D_01(wx * 0.08f, wz * 0.08f, 3);
            const float dirtVal   = dirtNoise.octave2D_01(wx * 0.06f, wz * 0.06f, 2);
            const float sandVal   = sandNoise.octave2D_01(wx * 0.05f, wz * 0.05f, 2);
            const float gravelVal = gravelNoise.octave2D_01(wx * 0.09f, wz * 0.09f, 2);

            BlockId surfaceBlock;
            if (rockVal > 0.72f)
                surfaceBlock = BLOCK_STONE;
            else if (surfaceY <= SEA_LEVEL + 2 && sandVal > 0.42f)
                surfaceBlock = BLOCK_SAND;
            else if (surfaceY < SEA_LEVEL)
                surfaceBlock = BLOCK_DIRT;
            else if (gravelVal > 0.74f)
                surfaceBlock = BLOCK_GRAVEL;
            else if (dirtVal > 0.65f)
                surfaceBlock = BLOCK_DIRT;
            else
                surfaceBlock = BLOCK_GRASS;

            BlockId subBlock = BLOCK_DIRT;
            if (surfaceBlock == BLOCK_SAND)
                subBlock = BLOCK_SAND;
            else if (surfaceBlock == BLOCK_GRAVEL)
                subBlock = BLOCK_GRAVEL;

            for (int y = 0; y <= surfaceY; ++y)
            {
                BlockId block;
                if (y == surfaceY)
                    block = surfaceBlock;
                else if (y > surfaceY - 3)
                    block = subBlock;
                else
                {
                    block         = BLOCK_STONE;
                    const float gx = wx * 0.14f, gy = y * 0.14f, gz = wz * 0.14f;
                    if (gravel3D.octave3D_01(gx, gy, gz, 2) > 0.84f)
                        block = BLOCK_GRAVEL;
                    else if (y <= 60 && coal3D.octave3D_01(gx, gy, gz, 2) > 0.80f)
                        block = BLOCK_COAL_ORE;
                    else if (y <= 40 && iron3D.octave3D_01(gx, gy, gz, 2) > 0.82f)
                        block = BLOCK_IRON_ORE;
                    else if (y <= 24 && gold3D.octave3D_01(gx, gy, gz, 2) > 0.85f)
                        block = BLOCK_GOLD_ORE;
                    else if (y <= 16 && crystal3D.octave3D_01(gx, gy, gz, 2) > 0.87f)
                        block = BLOCK_CRYSTAL_ORE;
                }
                chunk.setBlock(x, y, z, block);
            }

            if (surfaceY < SEA_LEVEL)
                for (int y = surfaceY + 1; y <= SEA_LEVEL; ++y)
                    chunk.setBlock(x, y, z, BLOCK_WATER);
        }
}

}  // namespace

TEST_CASE("WorldConfig: каталог worlds.json парсится, activeWorld = overworld")
{
    const auto catalog = loadCatalog();
    CHECK(catalog.size() == 3);
    CHECK(catalog.activeId() == "overworld");
    const auto* classic = catalog.byId("classic");
    const auto* ow      = catalog.byId("overworld");
    const auto* jd      = catalog.byId("jelly_depths");
    REQUIRE(classic);
    REQUIRE(ow);
    REQUIRE(jd);

    CHECK(classic->seed == 42);
    CHECK(classic->regions.empty());
    CHECK(classic->biomes.seed == 1337);
    CHECK(classic->biomes.macroCellSize == doctest::Approx(64.0f));
    CHECK(classic->biomes.blendWidth == doctest::Approx(16.0f));
    CHECK(classic->biomes.frequency[0] == doctest::Approx(0.40f));
    CHECK(classic->seaLevel == 38);

    CHECK(ow->regions.size() == 4);
    CHECK(ow->seed == 1337);
    CHECK(ow->seaLevel == 38);
    CHECK(jd->seaLevel == 34);
    CHECK(ow->biomes.regionModulator == ow);
    CHECK(jd->biomes.regionModulator == jd);
    CHECK(catalog.warnings().empty());
}

TEST_CASE("WorldConfig: пресет classic в JSON совпадает с classicWorldDef()")
{
    const auto catalog = loadCatalog();
    const auto* classic = catalog.byId("classic");
    REQUIRE(classic);
    const worldcfg::WorldDef ref = worldcfg::classicWorldDef();

    CHECK(classic->id == ref.id);
    CHECK(classic->seed == ref.seed);
    CHECK(classic->spawnX == ref.spawnX);
    CHECK(classic->spawnZ == ref.spawnZ);
    CHECK(classic->seaLevel == ref.seaLevel);
    CHECK(classic->waterEnabled == ref.waterEnabled);
    CHECK(classic->biomes.seed == ref.biomes.seed);
    CHECK(classic->biomes.macroCellSize == doctest::Approx(ref.biomes.macroCellSize));
    CHECK(classic->biomes.blendWidth == doctest::Approx(ref.biomes.blendWidth));
    for (size_t i = 0; i < classic->biomes.frequency.size(); ++i)
        CHECK(classic->biomes.frequency[i] == doctest::Approx(ref.biomes.frequency[i]));
    CHECK(classic->terrain.baseHeight == doctest::Approx(ref.terrain.baseHeight));
    CHECK(classic->terrain.amplitude == doctest::Approx(ref.terrain.amplitude));
    CHECK(classic->terrain.terrainFreq == doctest::Approx(ref.terrain.terrainFreq));
    CHECK(classic->terrain.octaves == ref.terrain.octaves);
    CHECK(classic->terrain.macroOffset == doctest::Approx(ref.terrain.macroOffset));
    CHECK(classic->terrain.macroShift == doctest::Approx(ref.terrain.macroShift));
    CHECK(classic->terrain.macroFreq == doctest::Approx(ref.terrain.macroFreq));
    CHECK(classic->terrain.macroOctaves == ref.terrain.macroOctaves);
    CHECK(classic->terrain.hills.amplitude == doctest::Approx(ref.terrain.hills.amplitude));
    CHECK(classic->terrain.lakes.enabled == ref.terrain.lakes.enabled);
    CHECK(classic->regions.empty());
    CHECK(ref.regions.empty());
}

TEST_CASE("WorldGenerator: classic воспроизводит прежний мир блок в блок")
{
    const auto catalog  = loadCatalog();
    const auto* classic = catalog.byId("classic");
    REQUIRE(classic);
    const worldcfg::WorldDef ref = worldcfg::classicWorldDef();

    for (const ChunkKey key : {ChunkKey{0, 0, 0}, ChunkKey{-3, 0, 7}, ChunkKey{5, 0, -2}, ChunkKey{12, 0, 9}})
    {
        ChunkData legacy(key);
        generateLegacyReference(legacy);

        ChunkData fromJson(key);
        worldgen::generate(fromJson, *classic);
        CHECK(fromJson.rawBlocks() == legacy.rawBlocks());

        ChunkData fromCode(key);
        worldgen::generate(fromCode, ref);
        CHECK(fromCode.rawBlocks() == legacy.rawBlocks());

        ChunkData legacyOverload(key);
        worldgen::generate(legacyOverload);
        CHECK(legacyOverload.rawBlocks() == legacy.rawBlocks());
    }
}

TEST_CASE("WorldConfig: веса регионов overworld")
{
    const auto catalog = loadCatalog();
    const auto* ow     = catalog.byId("overworld");
    REQUIRE(ow);
    REQUIRE(ow->regions.size() == 4);

    auto weightAt = [&](double wx, double wz, size_t idx) {
        float w[worldcfg::kMaxRegions] = {0};
        ow->regionWeights(wx, wz, w);
        return w[idx];
    };
    float wtmp[worldcfg::kMaxRegions] = {0};

    CHECK(weightAt(0, 0, 0) > doctest::Approx(0.99f));
    CHECK(weightAt(1500, 0, 1) > doctest::Approx(0.99f));
    CHECK(std::fabs(weightAt(1000, 0, 0) - weightAt(1000, 0, 1)) < doctest::Approx(0.05f));
    CHECK(weightAt(0, -2200, 2) > doctest::Approx(0.99f));
    CHECK(weightAt(0, 3000, 3) > doctest::Approx(0.99f));

    // Настоящее перекрытие: (0,-1500) — равнина ≈1 и граница сев. снегов ≈0.5.
    // Σ сырых весов > 1 → нормализация, база получает 0, Σ = 1.
    const float baseW = ow->regionWeights(0, -1500, wtmp);
    float sum         = 0;
    for (int i = 0; i < 4; ++i)
        sum += wtmp[i];
    CHECK(wtmp[1] > doctest::Approx(0.3f));
    CHECK(wtmp[2] > doctest::Approx(0.2f));
    CHECK(baseW == doctest::Approx(0.0f));
    CHECK(std::fabs(sum - 1.0f) < doctest::Approx(1e-4f));

    // Вне перекрытия: Σ + база = 1
    const float baseW2 = ow->regionWeights(2300, 0, wtmp);
    float sum2         = 0;
    for (int i = 0; i < 4; ++i)
        sum2 += wtmp[i];
    CHECK(std::fabs(baseW2 + sum2 - 1.0f) < doctest::Approx(1e-4f));
}

TEST_CASE("WorldConfig: регионы модулируют геометрию, материалы, погоду и рельеф")
{
    const auto catalog = loadCatalog();
    const auto* ow     = catalog.byId("overworld");
    REQUIRE(ow);

    // Модуляция geometry: curvatureScale/softnessScale по весам регионов.
    {
        float cur = 0.7f, soft = 0.0f;
        ow->modulate(0, 0, cur, soft);  // горы: curvatureScale 1.2
        CHECK(cur == doctest::Approx(0.84f));

        cur = 0.7f;
        soft = 0.3f;
        ow->modulate(0, -2200, cur, soft);  // сев. снега: scale 0/0
        CHECK(std::fabs(cur) < doctest::Approx(1e-3f));
        CHECK(std::fabs(soft) < doctest::Approx(1e-3f));

        cur = 0.8f;
        soft = 0.8f;
        ow->modulate(1500, 0, cur, soft);  // равнина: curvatureScale 0.5
        CHECK(cur == doctest::Approx(0.4f));

        cur = 1.0f;
        soft = 1.0f;
        ow->modulate(0, 0, cur, soft);  // 1.0 * 1.2 → clamp 1.0
        CHECK(cur <= 1.0f + 1e-6f);
    }

    // Биомы видят региональную модуляцию через regionModulator.
    {
        const auto s = biome::sample(ow->biomes, 0.0, -2200.0);
        CHECK(s.curvature == doctest::Approx(0.0f));
        CHECK(s.softness == doctest::Approx(0.0f));
        const auto g = biome::sample(ow->biomes, 0.0, 0.0);
        CHECK(g.curvature <= 1.0f + 1e-6f);
    }

    // baseHeight: горы 55 → равнина 36 с плавным переходом.
    {
        const float h0    = ow->sampleTerrain(0, 0).baseHeight;
        const float h1500 = ow->sampleTerrain(1500, 0).baseHeight;
        const float h1000 = ow->sampleTerrain(1000, 0).baseHeight;
        CHECK(h0 == doctest::Approx(55.0f).epsilon(0.01));
        CHECK(h1500 == doctest::Approx(36.0f).epsilon(0.02));
        CHECK(h1000 > 42.0f);
        CHECK(h1000 < 49.0f);

        float prev = ow->sampleTerrain(900, 0).baseHeight;
        bool mono  = true;
        for (double r = 920; r <= 1100; r += 20)
        {
            const float cur = ow->sampleTerrain(r, 0).baseHeight;
            if (cur > prev + 0.01f)
                mono = false;
            prev = cur;
        }
        CHECK(mono);
    }

    // Материалы: снег на севере/юге.
    CHECK(ow->sampleMaterials(0, 0).surfacePrimary == BLOCK_GRASS);
    CHECK(ow->sampleMaterials(0, -2200).surfacePrimary == BLOCK_SNOW);
    CHECK(ow->sampleMaterials(0, 3000).surfacePrimary == BLOCK_SNOW);

    // Погода (заготовка данных).
    CHECK(ow->sampleWeather(0, -2200).type == worldcfg::WeatherType::Snow);
    CHECK(ow->sampleWeather(0, -2200).temperature < -10.0f);
    CHECK(ow->sampleWeather(0, 0).type == worldcfg::WeatherType::Clear);
    const auto wBlend = ow->sampleWeather(0, -1500);
    CHECK(wBlend.temperature < 15.0f);
    CHECK(wBlend.temperature > -16.0f);
}

TEST_CASE("WorldGenerator: генерация по мирам, снег, озёра, швы и спавн")
{
    const auto catalog = loadCatalog();
    const auto* ow     = catalog.byId("overworld");
    const auto* jd     = catalog.byId("jelly_depths");
    REQUIRE(ow);
    REQUIRE(jd);

    // Центр (горы): чанк не пуст, есть камень и воздух.
    ChunkData c0({0, 0, 0});
    worldgen::generate(c0, *ow);
    auto h0 = histogram(c0);
    CHECK(h0[BLOCK_STONE] > 0);
    CHECK(h0[BLOCK_AIR] > 0);

    // Детерминизм.
    ChunkData c0b({0, 0, 0});
    worldgen::generate(c0b, *ow);
    CHECK(c0b.rawBlocks() == c0.rawBlocks());

    // Северные снега: z=-2200 → чанк -138.
    ChunkData cn({0, 0, -138});
    worldgen::generate(cn, *ow);
    CHECK(histogram(cn)[BLOCK_SNOW] > 0);

    // Равнина с озёрами: полоса чанков r=1400..2000, ищем воду.
    int waterChunks = 0;
    for (int cx = 88; cx <= 124 && waterChunks < 3; ++cx)
    {
        ChunkData cp({cx, 0, 0});
        worldgen::generate(cp, *ow);
        if (histogram(cp)[BLOCK_WATER] > 0)
            ++waterChunks;
    }
    CHECK(waterChunks > 0);

    // jelly_depths: свой сид — своя местность, есть содержимое.
    ChunkData cj({0, 0, 0});
    worldgen::generate(cj, *jd);
    CHECK(cj.rawBlocks() != c0.rawBlocks());
    CHECK(cj.maxFilledY() > 0);

    // Нет обрыва рельефа на границе гор/равнины (r = 1000).
    {
        int prev = topSolid(*ow, 900, 5), worst = 0;
        for (int x = 901; x <= 1100; ++x)
        {
            const int y = topSolid(*ow, x, 5);
            worst       = std::max(worst, std::abs(y - prev));
            prev        = y;
        }
        CHECK(worst <= 5);
    }

    // surfaceHeight() == то, что строит generate().
    {
        bool ok = true;
        for (int x = -40; x <= 40 && ok; x += 8)
            for (int z = -40; z <= 40 && ok; z += 8)
                ok = worldgen::surfaceHeight(*ow, x, z) == topSolid(*ow, x, z) ||
                     worldgen::surfaceHeight(*ow, x, z) < ow->seaLevel;
        CHECK(ok);
    }

    // spawnHeight над реальной поверхностью.
    {
        bool ok = true;
        for (uint32_t seed : {1u, 7u, 42u, 1337u, 9021u, 123456u})
            for (float sx : {0.0f, 500.0f, 1500.0f})
            {
                worldcfg::WorldDef w = *ow;
                w.seed               = seed;
                w.spawnX             = sx;
                w.spawnZ             = 0;
                const float y        = worldgen::spawnHeight(w);
                const int surf       = worldgen::surfaceHeight(w, sx, 0);
                if (!(y >= surf + 2))
                    ok = false;
            }
        CHECK(ok);
    }
}

TEST_CASE("WorldGenerator: overworld spawn above sea level")
{
    const auto catalog = loadCatalog();
    const auto* ow     = catalog.byId("overworld");
    REQUIRE(ow);
    const float spawnY  = worldgen::spawnHeight(*ow);
    const int surf      = worldgen::surfaceHeight(*ow, ow->spawnX, ow->spawnZ);
    const int surfX1000 = worldgen::surfaceHeight(*ow, 1000.0, 0.0);
    const int surfX1500 = worldgen::surfaceHeight(*ow, 1500.0, 0.0);
    MESSAGE("overworld spawnY=", spawnY, " surface(0,0)=", surf, " surface(1000,0)=", surfX1000,
            " surface(1500,0)=", surfX1500, " seaLevel=", ow->seaLevel);
    // Центральные горы (r < 1000): поверхность выше уровня моря, спавн — над рельефом.
    CHECK(surf > ow->seaLevel);
    CHECK(surf > 50);
    CHECK(spawnY >= static_cast<float>(surf) + 2.0f);
    // Под ногами спавна есть твёрдая земля: верхний блок колонки спавна — не вода/воздух,
    // а сам спавн выше него на зазор (spawnHeight = top + 1 + 2, чтобы игрок мягко опустился).
    ChunkData c({0, 0, 0});
    worldgen::generate(c, *ow);
    const BlockId ground = c.getBlock(0, surf, 0);
    CHECK(ground != BLOCK_AIR);
    CHECK(ground != BLOCK_WATER);
}

TEST_CASE("WorldConfig: защита от некорректного JSON")
{
    // Более 16 регионов: лишние отбрасываются, переполнения стека нет.
    {
        std::string js = R"({"worlds":[{"id":"many","regions":[)";
        for (int i = 0; i < 20; ++i)
        {
            if (i)
                js += ",";
            js += R"({"name":"r)" + std::to_string(i) + R"(","ring":{"rMin":)" + std::to_string(i * 100) +
                  R"(,"rMax":)" + std::to_string(i * 100 + 100) + R"(},"blend":50})";
        }
        js += "]}]}";
        worldcfg::WorldCatalog cat;
        CHECK(cat.loadFromString(js));
        const auto* mw = cat.byId("many");
        REQUIRE(mw);
        CHECK(mw->regions.size() == worldcfg::kMaxRegions);
        CHECK_FALSE(cat.warnings().empty());
        float cur = 0.5f, soft = 0.5f;
        mw->modulate(950, 0, cur, soft);
        (void)mw->sampleTerrain(950, 0);
        (void)mw->sampleMaterials(950, 0);
        ChunkData c({59, 0, 0});
        worldgen::generate(c, *mw);
        CHECK(std::isfinite(cur));
        CHECK(std::isfinite(soft));
    }

    // blend = 0 не даёт NaN.
    {
        worldcfg::WorldCatalog cat;
        CHECK(cat.loadFromString(R"({"worlds":[{"id":"b0","regions":[
            {"name":"z","ring":{"rMin":100,"rMax":200},"blend":0,
             "terrain":{"baseHeight":80}}]}]})"));
        const auto* bw = cat.byId("b0");
        REQUIRE(bw);
        CHECK(bw->regions[0].blend >= worldcfg::kMinBlend);
        CHECK_FALSE(cat.warnings().empty());
        worldcfg::WorldDef w;
        worldcfg::Region r;
        r.useRing = true;
        r.rMin    = 100;
        r.rMax    = 200;
        r.blend   = 0.0f;  // в обход парсера
        w.regions.push_back(r);
        bool finite = true;
        for (double d = 0; d <= 300; d += 0.5)
        {
            float ww[worldcfg::kMaxRegions];
            const float bw0 = w.regionWeights(d, 0, ww);
            finite          = finite && std::isfinite(bw0) && std::isfinite(ww[0]);
        }
        CHECK(finite);
    }

    // Опечатка в activeWorld → первый мир; битый JSON → пустой каталог.
    {
        worldcfg::WorldCatalog cat;
        CHECK(cat.loadFromString(R"({"activeWorld":"overwrold","worlds":[{"id":"a"},{"id":"b"}]})"));
        CHECK(cat.active() != nullptr);
        CHECK(cat.activeId() == "a");
        CHECK_FALSE(cat.warnings().empty());
        worldcfg::WorldCatalog empty;
        CHECK_FALSE(empty.loadFromString("{ not json"));
        CHECK(empty.size() == 0);
        CHECK(empty.active() == nullptr);
    }

    // Кривые числа и имена блоков не роняют и не ломают мир.
    {
        worldcfg::WorldCatalog cat;
        CHECK(cat.loadFromString(R"({"worlds":[{"id":"w","seed":4000000000,
            "water":{"seaLevel":9999},
            "geometry":{"macroCellSize":0,"blendWidth":-5},
            "terrain":{"octaves":4.7,"macroOctaves":99},
            "materials":{"surfacePrimary":"gras","subDepth":-3,
                         "ores":[{"block":"unobtainium","octaves":0}]}}]})"));
        const auto* w = cat.byId("w");
        REQUIRE(w);
        CHECK(w->seed == 4000000000u);
        CHECK(w->seaLevel == CHUNK_SIZE_Y - 2);
        CHECK(w->biomes.macroCellSize >= doctest::Approx(8.0f));
        CHECK(w->biomes.blendWidth >= doctest::Approx(0.0f));
        CHECK(w->terrain.octaves == 4);
        CHECK(w->terrain.macroOctaves == 8);
        CHECK(w->materials.subDepth == 0);
        CHECK(w->materials.surfacePrimary == BLOCK_GRASS);
        ChunkData c({0, 0, 0});
        worldgen::generate(c, *w);
        CHECK(c.maxFilledY() < CHUNK_SIZE_Y);
        CHECK(cat.warnings().size() >= 6);
    }
}

TEST_CASE("WorldGenerator: seaLevel мира задаёт воду в генерации и в меше воды")
{
    const auto catalog = loadCatalog();
    const auto* jd     = catalog.byId("jelly_depths");
    REQUIRE(jd);
    CHECK(jd->seaLevel == 34);

    // Вода в jelly_depths не поднимается выше уровня моря мира.
    ChunkData c({0, 0, 0});
    worldgen::generate(c, *jd);
    int highestWater = -1;
    for (int y = 0; y < CHUNK_SIZE_Y; ++y)
        if (c.getBlock(0, y, 0) == BLOCK_WATER)
            highestWater = y;
    CHECK(highestWater <= jd->seaLevel);

    // Меш воды: чанк из сплошной воды (y 20..50). Уровень моря выше воды → граней нет.
    ChunkData waterChunk({0, 0, 0});
    for (int y = 20; y <= 50; ++y)
        for (int z = 0; z < CHUNK_SIZE_Z; ++z)
            for (int x = 0; x < CHUNK_SIZE_X; ++x)
                waterChunk.setBlock(x, y, z, BLOCK_WATER);

    ChunkInterleavedVertices vertsHigh;
    ax::IndexArray indsHigh;  // U_SHORT, как в ChunkVisuals для воды
    buildWaterMesh(waterChunk, nullptr, nullptr, nullptr, nullptr, vertsHigh, indsHigh, 52);
    CHECK(vertsHigh.empty());

    ChunkInterleavedVertices vertsLow;
    ax::IndexArray indsLow;
    buildWaterMesh(waterChunk, nullptr, nullptr, nullptr, nullptr, vertsLow, indsLow, 20);
    CHECK_FALSE(vertsLow.empty());

    // Меньше уровень моря → больше граней (боковые стенки выше уровня моря тоже видны).
    ChunkInterleavedVertices verts38;
    ax::IndexArray inds38;
    buildWaterMesh(waterChunk, nullptr, nullptr, nullptr, nullptr, verts38, inds38, 38);
    CHECK(verts38.size() <= vertsLow.size());
}

TEST_CASE("WorldSettings: seaLevel валидируется")
{
    WorldSettings ws;
    CHECK(ws.world.seaLevel == 38);
    CHECK(isValidWorldSettings(ws));

    ws.world.seaLevel = 0;
    CHECK_FALSE(isValidWorldSettings(ws));
    ws.world.seaLevel = CHUNK_SIZE_Y - 1;
    CHECK_FALSE(isValidWorldSettings(ws));
    ws.world.seaLevel = 1;
    CHECK(isValidWorldSettings(ws));
}

TEST_CASE("Снег: блок и тайл атласа")
{
    CHECK(BLOCK_SNOW == 11);
    CHECK(static_cast<int>(texgen::TILE_SNOW) == 11);
    CHECK(getBlockTileIndex(BLOCK_SNOW, 0) == texgen::TILE_SNOW);
    CHECK(getBlockTileIndex(BLOCK_SNOW, 2) == texgen::TILE_SNOW);
    CHECK(getBlockTileIndex(BLOCK_CRYSTAL_ORE, 0) == 10);

    // Тайл снега светлый (бело-голубой), а не запасной серый (слот 12).
    const auto snowPx  = texgen::paintTilePx(texgen::TILE_SNOW, 0.5f, 0.5f, 1337);
    const auto sparePx = texgen::paintTilePx(12, 0.5f, 0.5f, 1337);
    CHECK(snowPx[0] > 0.6f);
    CHECK(snowPx[1] > 0.6f);
    CHECK(snowPx[2] > 0.6f);
    CHECK((snowPx[0] + snowPx[1] + snowPx[2]) > (sparePx[0] + sparePx[1] + sparePx[2]));
}
