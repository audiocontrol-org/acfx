#pragma once

// run-pool.h: a fixed pool of std::thread running a list of jobs in a given order (host-side tool
// code, not core code).
//
// Models: plan docs/superpowers/plans/2026-12-16-a-type-encoder-cpp-scoring.md, Task 2: a fixed
//   number of workers, each with its own context (built once on its thread and kept across its
//   jobs); an atomic next index into the order; each job's result stored at the job's own list
//   index, so the results do not depend on scheduling. The first exception any job throws stops
//   the pool: no new job starts, the workers are joined, and the exception is rethrown to the
//   caller with the job's name prefixed.
// Omits: what a job does; progress reporting beyond an optional callback after each job.
// Reference: none (the TypeScript scorer runs serially).

#include <atomic>
#include <cstddef>
#include <exception>
#include <functional>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

namespace acfx::tools::a_type_encoder_scoring {

// Runs job(context, index) for each index of `order` on `jobs` threads; makeContext() builds one
// context per worker; results[index] receives each job's value. name(index) names a failing job.
template <class Result, class Context, class MakeContext, class Job, class Name>
void runPool(std::size_t jobs, const std::vector<std::size_t>& order, std::vector<std::optional<Result>>& results,
             MakeContext&& makeContext, Job&& job, Name&& name,
             const std::function<void(std::size_t done)>& progress = {}) {
    if (jobs == 0) {
        throw std::invalid_argument("runPool: the job count must be at least 1");
    }
    for (std::size_t i : order) {
        if (i >= results.size()) {
            throw std::out_of_range("runPool: run index " + std::to_string(i) + " beyond the results");
        }
    }
    std::atomic<std::size_t> next{0};
    std::atomic<std::size_t> done{0};
    std::atomic<bool> stop{false};
    std::mutex failureMutex;
    std::exception_ptr failure;
    std::string failureName;
    std::mutex progressMutex;
    auto worker = [&]() {
        try {
            Context context = makeContext();
            while (!stop.load()) {
                const std::size_t k = next.fetch_add(1);
                if (k >= order.size()) break;
                const std::size_t index = order[k];
                try {
                    results[index] = job(context, index);
                } catch (...) {
                    std::lock_guard<std::mutex> lock(failureMutex);
                    if (!failure) {
                        failure = std::current_exception();
                        failureName = name(index);
                    }
                    stop.store(true);
                    return;
                }
                const std::size_t d = done.fetch_add(1) + 1;
                if (progress) {
                    std::lock_guard<std::mutex> lock(progressMutex);
                    progress(d);
                }
            }
        } catch (...) {
            std::lock_guard<std::mutex> lock(failureMutex);
            if (!failure) {
                failure = std::current_exception();
                failureName = "worker setup";
            }
            stop.store(true);
        }
    };
    std::vector<std::thread> threads;
    threads.reserve(jobs);
    for (std::size_t t = 0; t < jobs; ++t) threads.emplace_back(worker);
    for (std::thread& t : threads) t.join();
    if (failure) {
        try {
            std::rethrow_exception(failure);
        } catch (const std::exception& e) {
            throw std::runtime_error(failureName + ": " + e.what());
        }
    }
}

}  // namespace acfx::tools::a_type_encoder_scoring
