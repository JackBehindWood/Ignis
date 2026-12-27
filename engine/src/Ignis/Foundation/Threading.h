#pragma once

#include <future>
#include <mutex>
#include <shared_mutex>
#include <utility>

namespace Ignis
{
using Mutex        = std::mutex;
using SharedMutex  = std::shared_mutex;
using FutureStatus = std::future_status;

template <typename T>
using UniqueLock = std::unique_lock<T>;
template <typename T>
using SharedLock = std::shared_lock<T>;
template <typename T>
using LockGuard = std::lock_guard<T>;
template <typename T>
using Future = std::future<T>;

template <typename F>
auto run_async(F&& task)
{
    return std::async(std::launch::async, std::forward<F>(task));
}

template <typename T>
bool is_ready(const Future<T>& future)
{
    return future.valid() && future.wait_for(std::chrono::seconds(0)) == FutureStatus::ready;
}
} // namespace Ignis
