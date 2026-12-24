#pragma once

#include <condition_variable>
#include <cstddef>
#include <functional>
#include <future>
#include <mutex>
#include <queue>
#include <thread>
#include <vector>

// Fixed-size worker pool with two primitives: Submit() for a one-off task
// that returns a std::future, and ParallelFor() for splitting an index range
// across the pool and blocking until every chunk has finished. ParallelFor
// is the primitive OpenOrd's per-iteration node update needs: "do X for
// every node, then continue only once all of them are done."
class ThreadPool {
public:
  explicit ThreadPool(size_t threadCount = DefaultThreadCount());
  ~ThreadPool();

  ThreadPool(const ThreadPool &) = delete;
  ThreadPool &operator=(const ThreadPool &) = delete;
  ThreadPool(ThreadPool &&) = delete;
  ThreadPool &operator=(ThreadPool &&) = delete;

  template <typename F, typename R = std::invoke_result_t<F>>
  std::future<R> Submit(F &&f);

  // Calls fn(i) for every i in [0, n), splitting the range into one chunk
  // per worker thread and blocking until all chunks complete. fn must be
  // safe to call concurrently from multiple threads over disjoint indices.
  void ParallelFor(size_t n, const std::function<void(size_t)> &fn);

  size_t ThreadCount() const { return m_workers.size(); }

  // Stops accepting new work and joins every worker. Safe to call more than
  // once (idempotent) and safe to omit -- the destructor calls it too.
  void Stop();

  static size_t DefaultThreadCount();

private:
  void workerLoop();
  // Pushes a raw task onto the shared queue. Submit() wraps a caller's
  // callable in a std::packaged_task to hand back a std::future; ParallelFor
  // does its own completion tracking (see the .cpp) and has no need for a
  // future per chunk, so it enqueues directly through this instead.
  void enqueue(std::function<void()> task);

  std::vector<std::thread> m_workers;
  std::queue<std::function<void()>> m_tasks;
  std::mutex m_mutex;
  std::condition_variable m_cv;
  bool m_stop = false;
};

#include "concurrency/thread_pool.tpp"
