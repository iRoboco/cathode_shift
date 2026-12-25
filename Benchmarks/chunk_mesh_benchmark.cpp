#include "ChunkMeshBuilder.h"
#include "WorldGenerator.h"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <new>
#include <vector>

namespace
{
struct AllocationStats
{
    size_t count = 0;
    size_t bytes = 0;
};
thread_local bool tracking = false;
thread_local AllocationStats allocations;
volatile double resultSink = 0;
}

// Считаем вызовы обычного C++ new в измеряемом потоке.
// Прямые malloc и внутренние выделения GPU сюда не входят.
void* operator new(size_t size)
{
    if (void* p = std::malloc(size ? size : 1))
    {
        if (tracking)
        {
            ++allocations.count;
            allocations.bytes += size;
        }
        return p;
    }
    throw std::bad_alloc();
}
void* operator new[](size_t size) { return ::operator new(size); }
void operator delete(void* p) noexcept { std::free(p); }
void operator delete[](void* p) noexcept { std::free(p); }
void operator delete(void* p, size_t) noexcept { std::free(p); }
void operator delete[](void* p, size_t) noexcept { std::free(p); }

namespace
{
struct Sample
{
    double milliseconds;
    AllocationStats allocations;
};

Sample measure(const std::vector<ChunkData>& chunks, bool interleaved)
{
    allocations = {};
    const auto start = std::chrono::steady_clock::now();
    tracking = true;
    for (const auto& chunk : chunks)
    {
        ax::IndexArray indices;
        if (interleaved)
        {
            ChunkInterleavedVertices vertices;
            buildChunkMesh(chunk, nullptr, nullptr, nullptr, nullptr, vertices, indices);
            if (!vertices.empty())
                resultSink = resultSink + vertices.data.back() + indices.size();
        }
        else
        {
            std::vector<ChunkVertex> vertices;
            buildChunkMesh(chunk, nullptr, nullptr, nullptr, nullptr, vertices, indices);
            const auto arrays = deinterleaveChunkVertices(vertices);
            if (!arrays.uvs.empty())
                resultSink = resultSink + arrays.uvs.back() + indices.size();
        }
    }
    tracking = false;
    const auto end = std::chrono::steady_clock::now();
    return {std::chrono::duration<double, std::milli>(end - start).count(), allocations};
}

void report(const char* label, std::vector<Sample> samples, size_t chunks)
{
    std::sort(samples.begin(), samples.end(), [](const auto& a, const auto& b) {
        return a.milliseconds < b.milliseconds;
    });
    const auto& median = samples[samples.size() / 2];
    std::printf("%s: median %.3f ms/chunk, %.2f new/chunk, %.1f KiB/chunk\n",
                label, median.milliseconds / chunks, double(median.allocations.count) / chunks,
                double(median.allocations.bytes) / chunks / 1024.0);
}
}

int main()
{
    std::vector<ChunkData> chunks;
    chunks.reserve(8);
    for (int i = 0; i < 8; ++i)
    {
        chunks.emplace_back(ChunkKey{i * 3 - 10, 0, i * 2 - 7});
        worldgen::generate(chunks.back());
    }
    for (int i = 0; i < 2; ++i)
    {
        measure(chunks, false);
        measure(chunks, true);
    }
    std::vector<Sample> legacy, packed;
    for (int i = 0; i < 11; ++i)
    {
        if (i % 2 == 0)
        {
            legacy.push_back(measure(chunks, false));
            packed.push_back(measure(chunks, true));
        }
        else
        {
            packed.push_back(measure(chunks, true));
            legacy.push_back(measure(chunks, false));
        }
    }
    std::printf("8 generated chunks, 11 rounds, CPU only, no neighbours or GPU resources\n");
    report("legacy build + deinterleave", legacy, chunks.size());
    report("interleaved build", packed, chunks.size());
    return 0;
}
