#include "ChunkJobScheduler.h"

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
