#include "doctest.h"
#include "ChunkManager.h"
#include <type_traits>
#include <utility>

static_assert(std::is_same_v<decltype(std::declval<ChunkData&>().rawBlocks()), const std::vector<BlockId>&>);

TEST_CASE("ChunkData: границы и индексация")
{
    ChunkData chunk({0, 0, 0});
    CHECK(chunk.isAllAir());
    CHECK(chunk.maxFilledY() == -1);
    chunk.setBlock(0, 0, 0, BLOCK_STONE);
    chunk.setBlock(CHUNK_SIZE_X - 1, CHUNK_SIZE_Y - 1, CHUNK_SIZE_Z - 1, BLOCK_WATER);
    CHECK(chunk.getBlock(0, 0, 0) == BLOCK_STONE);
    CHECK(chunk.getBlock(CHUNK_SIZE_X - 1, CHUNK_SIZE_Y - 1, CHUNK_SIZE_Z - 1) == BLOCK_WATER);
    CHECK(chunk.maxFilledY() == CHUNK_SIZE_Y - 1);
    CHECK_FALSE(chunk.isAllAir());
    const int invalid[][3] = {{-1, 0, 0}, {0, -1, 0}, {0, 0, -1},
                              {CHUNK_SIZE_X, 0, 0}, {0, CHUNK_SIZE_Y, 0}, {0, 0, CHUNK_SIZE_Z}};
    for (const auto& pos : invalid)
    {
        CHECK(chunk.getBlock(pos[0], pos[1], pos[2]) == BLOCK_AIR);
        chunk.setBlock(pos[0], pos[1], pos[2], BLOCK_DIRT);
    }
    CHECK(chunk.getBlock(0, 0, 0) == BLOCK_STONE);
    CHECK(chunk.getBlock(CHUNK_SIZE_X - 1, CHUNK_SIZE_Y - 1, CHUNK_SIZE_Z - 1) == BLOCK_WATER);
}

TEST_CASE("ChunkData: верхняя граница после удаления")
{
    ChunkData chunk({1, 0, -1});
    chunk.setBlock(3, 42, 4, BLOCK_WATER);
    CHECK(chunk.maxFilledY() == 42);
    chunk.setBlock(3, 42, 4, BLOCK_AIR);
    CHECK(chunk.getBlock(3, 42, 4) == BLOCK_AIR);
    CHECK(chunk.maxFilledY() == 42);
}

TEST_CASE("ChunkManager: проверка конфигурации")
{
    using Manager = ChunkManager;
    Manager::Config cfg;
    CHECK(Manager::isValidConfig(cfg));
    cfg.streaming.maxQueueSize = -1;
    CHECK_FALSE(Manager::isValidConfig(cfg));
    cfg = {};
    cfg.streaming.workerThreadCount = 0;
    CHECK_FALSE(Manager::isValidConfig(cfg));
    cfg = {};
    cfg.streaming.renderDistance = 0;
    CHECK_FALSE(Manager::isValidConfig(cfg));
    cfg = {};
    cfg.streaming.unloadMargin = -1;
    CHECK_FALSE(Manager::isValidConfig(cfg));
    cfg = {};
    cfg.streaming.maxMeshJobsInFlight = 0;
    CHECK_FALSE(Manager::isValidConfig(cfg));
    cfg = {};
    cfg.streaming.maxMeshAppliesPerFrame = 0;
    CHECK_FALSE(Manager::isValidConfig(cfg));
    cfg = {};
    cfg.streaming.maxGenerationsPerFrame = 0;
    CHECK_FALSE(Manager::isValidConfig(cfg));
    cfg = {};
    cfg.streaming.maxUnloadsPerFrame = -1;
    CHECK_FALSE(Manager::isValidConfig(cfg));
    cfg = {};
    cfg.streaming.maxDirtyRebuildsPerFrame = 0;
    CHECK_FALSE(Manager::isValidConfig(cfg));
    cfg = {};
    cfg.streaming.renderDistance = 23170;
    CHECK_FALSE(Manager::isValidConfig(cfg));
    cfg = {};
    cfg.streaming.unloadMargin = 23169;
    CHECK_FALSE(Manager::isValidConfig(cfg));
}

TEST_CASE("Настройки мира: бюджеты проверяются независимо от отображения")
{
    WorldSettings cfg;
    cfg.render.pixelArtAA = true;
    cfg.render.pixelateTiles = true;
    cfg.world.voronoiTerrain = false;
    CHECK(isValidWorldSettings(cfg));
    cfg.streaming.maxMeshJobsInFlight = 0;
    CHECK_FALSE(isValidWorldSettings(cfg));
    cfg.streaming.maxMeshJobsInFlight = 1;
    CHECK(isValidWorldSettings(cfg));
    CHECK(cfg.render.pixelArtAA);
    CHECK_FALSE(cfg.world.voronoiTerrain);
}
