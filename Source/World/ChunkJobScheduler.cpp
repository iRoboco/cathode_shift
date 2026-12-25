#include "ChunkJobScheduler.h"
#include "ChunkMeshPipeline.h"

ChunkJobScheduler::~ChunkJobScheduler()
{
    stop(TaskQueue::StopMode::Cancel);
}

void ChunkJobScheduler::start(int count, std::function<void()> workerLoop)
{
    if (!_workers.empty())
        return;
    for (int i = 0; i < count; ++i)
        _workers.emplace_back(workerLoop);
}

void ChunkJobScheduler::stop(TaskQueue::StopMode mode)
{
    _queue.signalStop(mode);
    for (auto& worker : _workers)
        if (worker.joinable())
            worker.join();
    _workers.clear();
}

bool ChunkJobScheduler::submitMesh(const std::shared_ptr<MeshJob>& job, const ChunkKey& key, int priority)
{
    return _queue.pushMesh(job, key, priority);
}

void ChunkJobScheduler::cancelMesh(std::shared_ptr<MeshJob>& job)
{
    if (job)
    {
        job->cancelled.store(true, std::memory_order_relaxed);
        job.reset();  // Поздний результат больше не совпадёт со ссылкой записи.
    }
}
