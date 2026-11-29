#include "client/MeshWorker.hpp"

namespace mc::client {

MeshWorker::MeshWorker(int threads) {
    for (int i = 0; i < std::max(1, threads); ++i) threads_.emplace_back([this] { run(); });
}

MeshWorker::~MeshWorker() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        stop_ = true;
    }
    cv_.notify_all();
    for (auto& t : threads_) t.join();
}

void MeshWorker::submit(MeshSnapshot&& snapshot, bool highPriority) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (highPriority) jobs_.push_front(std::move(snapshot));
        else jobs_.push_back(std::move(snapshot));
    }
    cv_.notify_one();
}

std::vector<std::unique_ptr<ChunkMeshResult>> MeshWorker::takeResults() {
    std::vector<std::unique_ptr<ChunkMeshResult>> out;
    std::lock_guard<std::mutex> lock(mutex_);
    out.swap(results_);
    return out;
}

int MeshWorker::pending() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return static_cast<int>(jobs_.size()) + running_;
}

void MeshWorker::run() {
    for (;;) {
        MeshSnapshot job;
        {
            std::unique_lock<std::mutex> lock(mutex_);
            cv_.wait(lock, [this] { return stop_ || !jobs_.empty(); });
            if (stop_) return;
            job = std::move(jobs_.front());
            jobs_.pop_front();
            ++running_;
        }
        auto result = std::make_unique<ChunkMeshResult>(buildChunkMesh(job));
        {
            std::lock_guard<std::mutex> lock(mutex_);
            results_.push_back(std::move(result));
            --running_;
        }
    }
}

}  // namespace mc::client
