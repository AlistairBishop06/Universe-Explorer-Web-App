#include "engine/jobs/ThreadPool.hpp"

#include <algorithm>

namespace oc {

ThreadPool::ThreadPool(std::size_t workerCount) {
  workerCount = std::max<std::size_t>(1, workerCount);
  workers_.reserve(workerCount);
  for (std::size_t index = 0; index < workerCount; ++index) {
    workers_.emplace_back([this]() { workerLoop(); });
  }
}

ThreadPool::~ThreadPool() {
  {
    std::lock_guard lock(mutex_);
    stopping_ = true;
  }

  condition_.notify_all();

  for (std::thread& worker : workers_) {
    if (worker.joinable()) {
      worker.join();
    }
  }
}

std::size_t ThreadPool::defaultWorkerCount() {
  const std::size_t hardware = std::thread::hardware_concurrency();
  return hardware > 2 ? hardware - 1 : 1;
}

void ThreadPool::workerLoop() {
  while (true) {
    std::function<void()> task;
    {
      std::unique_lock lock(mutex_);
      condition_.wait(lock, [this]() { return stopping_ || !tasks_.empty(); });
      if (stopping_ && tasks_.empty()) {
        return;
      }

      task = std::move(tasks_.front());
      tasks_.pop();
    }

    task();
  }
}

} // namespace oc

