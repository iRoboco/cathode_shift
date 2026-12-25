#include "doctest.h"
#include "ChunkJobScheduler.h"
#include "ChunkMeshPipeline.h"
#include <atomic>
#include <future>

using TaskQueue = ChunkJobScheduler::TaskQueue;

TEST_CASE("TaskQueue: Drain завершает ожидающие задачи по приоритету")
{
    TaskQueue queue;
    CHECK(queue.push({1, 0, 0}, 3));
    CHECK(queue.push({2, 0, 0}, 1));
    queue.signalStop(TaskQueue::StopMode::Drain);
    CHECK_FALSE(queue.push({3, 0, 0}, 0));
    TaskQueue::Item item;
    REQUIRE(queue.pop(item));
    CHECK(item.key.x == 2);
    REQUIRE(queue.pop(item));
    CHECK(item.key.x == 1);
    CHECK_FALSE(queue.pop(item));
}

TEST_CASE("TaskQueue: Cancel удаляет ожидающие задачи и допускает сброс")
{
    TaskQueue queue;
    REQUIRE(queue.push({1, 0, 0}, 0));
    queue.signalStop(TaskQueue::StopMode::Cancel);
    TaskQueue::Item item;
    CHECK_FALSE(queue.pop(item));
    CHECK_FALSE(queue.push({2, 0, 0}, 0));
    queue.clearAndReset();
    REQUIRE(queue.push({3, 0, 0}, 0));
    REQUIRE(queue.pop(item));
    CHECK(item.key.x == 3);
}

TEST_CASE("TaskQueue: остановка пробуждает ожидающего воркера")
{
    TaskQueue queue;
    auto worker = std::async(std::launch::async, [&] {
        TaskQueue::Item item;
        return queue.pop(item);
    });
    queue.signalStop(TaskQueue::StopMode::Cancel);
    CHECK_FALSE(worker.get());
}

TEST_CASE("TaskQueue: метка генерации сохраняется при передаче воркеру")
{
    TaskQueue queue;
    const ChunkGenerationStamp stamp{7, 42};
    REQUIRE(queue.push({1, 0, 0}, 0, stamp));
    TaskQueue::Item item;
    REQUIRE(queue.pop(item));
    CHECK(item.generation.matches(stamp));
    CHECK_FALSE(item.generation.matches({7, 43}));
}

TEST_CASE("Планировщик: завершение и повторный запуск воркеров")
{
    ChunkJobScheduler scheduler;
    std::atomic<int> processed{0};
    auto loop = [&] {
        TaskQueue::Item item;
        while (scheduler.queue().pop(item))
            ++processed;
    };
    REQUIRE(scheduler.queue().push({1, 0, 0}, 0));
    scheduler.start(2, loop);
    scheduler.stop(TaskQueue::StopMode::Drain);
    CHECK(processed == 1);
    scheduler.queue().clearAndReset();
    REQUIRE(scheduler.queue().push({2, 0, 0}, 0));
    scheduler.start(1, loop);
    scheduler.stop(TaskQueue::StopMode::Drain);
    CHECK(processed == 2);
}

TEST_CASE("Планировщик: приоритет, отмена и отказ остановленной очереди")
{
    ChunkJobScheduler scheduler;
    auto job = std::make_shared<MeshJob>();
    REQUIRE(scheduler.queue().push({1, 0, 0}, 2));
    REQUIRE(scheduler.submitMesh(job, {2, 0, 0}, 2));
    TaskQueue::Item item;
    REQUIRE(scheduler.queue().pop(item));
    CHECK(item.mesh == job);  // При равной дальности меш раньше генерации.
    ChunkJobScheduler::cancelMesh(job);
    CHECK_FALSE(job);
    CHECK(item.mesh->cancelled.load());
    REQUIRE(scheduler.queue().pop(item));
    scheduler.stop(TaskQueue::StopMode::Cancel);
    CHECK_FALSE(scheduler.submitMesh(item.mesh, {3, 0, 0}, 0));
    CHECK_FALSE(scheduler.submitMesh(nullptr, {3, 0, 0}, 0));
}
