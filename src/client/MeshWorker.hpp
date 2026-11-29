#pragma once
#include <condition_variable>
#include <deque>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

#include "client/ChunkMesher.hpp"

namespace mc::client {

// Runs buildChunkMesh() on background threads. Jobs own their snapshot, so no locking of the world
// is needed.
class MeshWorker {
public:
    explicit MeshWorker(int threads);
    ~MeshWorker();

    void submit(MeshSnapshot&& snapshot, bool highPriority);
    std::vector<std::unique_ptr<ChunkMeshResult>> takeResults();
    int pending() const;

private:
    void run();

    mutable std::mutex mutex_;
    std::condition_variable cv_;
    std::deque<MeshSnapshot> jobs_;
    std::vector<std::unique_ptr<ChunkMeshResult>> results_;
    std::vector<std::thread> threads_;
    int running_ = 0;
    bool stop_ = false;
};

}  // namespace mc::client
