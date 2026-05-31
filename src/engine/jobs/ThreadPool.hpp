#pragma once

#include "engine/core/Types.hpp"

#include <condition_variable>
#include <functional>
#include <future>
#include <mutex>
#include <queue>
#include <thread>
#include <type_traits>
#include <vector>

namespace oc {

class ThreadPool {
public:
  explicit ThreadPool(std::size_t workerCount = defaultWorkerCount());
  ~ThreadPool();

  ThreadPool(const ThreadPool&) = delete;
  ThreadPool& operator=(const ThreadPool&) = delete;

  template <typename Fn>
  auto submit(Fn&& fn) -> std::future<std::invoke_result_t<Fn>> {
    using Result = std::invoke_result_t<Fn>;

    auto task = std::make_shared<std::packaged_task<Result()>>(std::forward<Fn>(fn));
    std::future<Result> future = task->get_future();

    {
      std::lock_guard lock(mutex_);
      tasks_.emplace([task]() { (*task)(); });
    }

    condition_.notify_one();
    return future;
  }

  std::size_t workerCount() const {
    return workers_.size();
  }

  static std::size_t defaultWorkerCount();

private:
  void workerLoop();

  std::vector<std::thread> workers_;
  std::queue<std::function<void()>> tasks_;
  mutable std::mutex mutex_;
  std::condition_variable condition_;
  bool stopping_{false};
};

} // namespace oc

