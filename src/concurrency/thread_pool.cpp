#include "concurrency/thread_pool.hpp"
#include <algorithm>
#include <stdexcept>

ThreadPool::ThreadPool(size_t threadCount) {
  size_t count = threadCount == 0 ? 1 : threadCount;
  m_workers.reserve(count);
  for (size_t i = 0; i < count; i++)
    m_workers.emplace_back([this]() { workerLoop(); });
}

ThreadPool::~ThreadPool() { Stop(); }

size_t ThreadPool::DefaultThreadCount() {
  unsigned n = std::thread::hardware_concurrency();
  return n == 0 ? 1 : static_cast<size_t>(n);
}

void ThreadPool::workerLoop() {
  for (;;) {
    std::function<void()> task;
    {
      std::unique_lock<std::mutex> lock(m_mutex);
      m_cv.wait(lock, [this]() { return m_stop || !m_tasks.empty(); });
      if (m_stop && m_tasks.empty())
        return;
      task = std::move(m_tasks.front());
      m_tasks.pop();
    }
    task();
  }
}

void ThreadPool::enqueue(std::function<void()> task) {
  {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_stop)
      throw std::runtime_error("ThreadPool::enqueue called after Stop()");
    m_tasks.push(std::move(task));
  }
  m_cv.notify_one();
}

void ThreadPool::ParallelFor(size_t n, const std::function<void(size_t)> &fn) {
  if (n == 0)
    return;

  size_t chunkCount = std::min(n, std::max<size_t>(1, m_workers.size()));

  // A plain mutex/condition-variable counter, rather than std::latch, so
  // "every chunk has finished" is a vanilla happens-before edge any
  // tooling (including ThreadSanitizer) unambiguously understands.
  std::mutex doneMutex;
  std::condition_variable doneCv;
  size_t remaining = chunkCount;

  size_t base = n / chunkCount;
  size_t remainder = n % chunkCount;
  size_t begin = 0;
  for (size_t c = 0; c < chunkCount; c++) {
    size_t count = base + (c < remainder ? 1 : 0);
    size_t end = begin + count;
    enqueue([&fn, begin, end, &doneMutex, &doneCv, &remaining]() {
      for (size_t i = begin; i < end; i++)
        fn(i);
      // notify_one() happens while still holding doneMutex, not after
      // releasing it: the waiting thread can only re-acquire doneMutex (and
      // so only return from wait()) once this critical section -- and thus
      // every touch of doneMutex/doneCv/remaining this chunk's task makes --
      // is completely finished. Calling notify_one() after releasing the
      // lock leaves a window where the waiter's predicate (remaining == 0)
      // can already be satisfied and wait() can return -- via a spurious
      // wakeup, needing no notification at all -- while this thread is
      // still about to touch doneCv, which by then may be a dangling
      // reference into a stack frame ParallelFor has already returned from
      // and the caller has already reused (observed as stack corruption).
      std::lock_guard<std::mutex> lock(doneMutex);
      remaining--;
      if (remaining == 0)
        doneCv.notify_one();
    });
    begin = end;
  }

  std::unique_lock<std::mutex> lock(doneMutex);
  doneCv.wait(lock, [&remaining]() { return remaining == 0; });
}

void ThreadPool::Stop() {
  {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_stop)
      return;
    m_stop = true;
  }
  m_cv.notify_all();
  for (std::thread &worker : m_workers)
    if (worker.joinable())
      worker.join();
  m_workers.clear();
}
