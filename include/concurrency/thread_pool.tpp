#pragma once

#include "concurrency/thread_pool.hpp"
#include <stdexcept>
#include <utility>

template <typename F, typename R>
std::future<R> ThreadPool::Submit(F &&f) {
  auto task = std::make_shared<std::packaged_task<R()>>(std::forward<F>(f));
  std::future<R> result = task->get_future();
  enqueue([task]() { (*task)(); });
  return result;
}
