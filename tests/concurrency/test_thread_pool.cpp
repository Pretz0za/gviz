// ThreadPool: fixed-size worker pool with Submit() (one-off work -> future)
// and ParallelFor() (blocking, every index in [0, n) exactly once). These
// tests actually run work on worker threads rather than just checking the
// API compiles, and specifically stress ParallelFor under real contention
// (many threads, many indices) to catch races in the chunk-splitting logic.

#include "catch_amalgamated.hpp"
#include "concurrency/thread_pool.hpp"

#include <atomic>
#include <numeric>
#include <vector>

TEST_CASE("Submit executes work on a worker thread and returns its result",
         "[concurrency][thread_pool]") {
  ThreadPool pool(4);
  std::future<int> result = pool.Submit([]() { return 21 * 2; });
  REQUIRE(result.get() == 42);
}

TEST_CASE("Multiple Submit calls all actually execute", "[concurrency][thread_pool]") {
  ThreadPool pool(4);
  std::atomic<int> counter{0};
  std::vector<std::future<void>> futures;
  for (int i = 0; i < 100; i++)
    futures.push_back(pool.Submit([&counter]() { counter.fetch_add(1); }));
  for (auto &f : futures)
    f.get();
  REQUIRE(counter.load() == 100);
}

TEST_CASE("ParallelFor touches every index in [0, n) exactly once under contention",
         "[concurrency][thread_pool]") {
  constexpr size_t n = 200'000;
  ThreadPool pool(std::max(2u, std::thread::hardware_concurrency()));

  std::vector<std::atomic<int>> claims(n);
  for (auto &c : claims)
    c.store(0);

  pool.ParallelFor(n, [&](size_t i) { claims[i].fetch_add(1); });

  for (size_t i = 0; i < n; i++)
    REQUIRE(claims[i].load() == 1);
}

TEST_CASE("ParallelFor blocks until every chunk has finished before returning",
         "[concurrency][thread_pool]") {
  constexpr size_t n = 50'000;
  ThreadPool pool(8);

  std::atomic<size_t> completed{0};
  pool.ParallelFor(n, [&](size_t) { completed.fetch_add(1); });

  REQUIRE(completed.load() == n);
}

TEST_CASE("ParallelFor with n == 0 calls the function zero times", "[concurrency][thread_pool]") {
  ThreadPool pool(4);
  std::atomic<int> calls{0};
  pool.ParallelFor(0, [&](size_t) { calls.fetch_add(1); });
  REQUIRE(calls.load() == 0);
}

TEST_CASE("ParallelFor with n == 1 calls the function exactly once, for index 0",
         "[concurrency][thread_pool]") {
  ThreadPool pool(4);
  std::atomic<int> calls{0};
  std::atomic<size_t> seenIndex{999};
  pool.ParallelFor(1, [&](size_t i) {
    calls.fetch_add(1);
    seenIndex.store(i);
  });
  REQUIRE(calls.load() == 1);
  REQUIRE(seenIndex.load() == 0u);
}

TEST_CASE("ParallelFor works correctly with a single-threaded pool",
         "[concurrency][thread_pool]") {
  constexpr size_t n = 10'000;
  ThreadPool pool(1);
  std::vector<std::atomic<int>> claims(n);
  for (auto &c : claims)
    c.store(0);
  pool.ParallelFor(n, [&](size_t i) { claims[i].fetch_add(1); });
  for (size_t i = 0; i < n; i++)
    REQUIRE(claims[i].load() == 1);
}

TEST_CASE("A pool can be constructed and destroyed while completely idle",
         "[concurrency][thread_pool]") {
  REQUIRE_NOTHROW([]() { ThreadPool pool(4); }());
}

TEST_CASE("Stop() is idempotent and safe to call explicitly before destruction",
         "[concurrency][thread_pool]") {
  ThreadPool pool(4);
  pool.ParallelFor(1000, [](size_t) {});
  REQUIRE_NOTHROW(pool.Stop());
  REQUIRE_NOTHROW(pool.Stop());
}

TEST_CASE("Destroying a pool while work is still queued drains the queue "
         "before joining, with no leaked threads or double-join",
         "[concurrency][thread_pool]") {
  std::atomic<int> counter{0};
  {
    ThreadPool pool(4);
    for (int i = 0; i < 1000; i++)
      pool.Submit([&counter]() { counter.fetch_add(1); });
  }
  REQUIRE(counter.load() == 1000);
}

TEST_CASE("DefaultThreadCount is at least 1", "[concurrency][thread_pool]") {
  REQUIRE(ThreadPool::DefaultThreadCount() >= 1u);
}
