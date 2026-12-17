#pragma once

#include <algorithm>
#include <chrono>
#include <cmath>
#include <functional>
#include <limits>
#include <mutex>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <utility>

// rate limiter with 3 algorithms
// TOKEN_BUCKET
// LEAKY_BUCKET
// FIXED_WINDOW

enum class Algorithm
{
    TOKEN_BUCKET,
    LEAKY_BUCKET,
    FIXED_WINDOW
};

class RateLimiter
{
  public:
    using Clock = std::chrono::steady_clock;
    using Now = std::function<Clock::time_point()>;

    // rate means requests/second for buckets and seconds/window for fixed windows.
    // A custom monotonic clock allows deterministic tests without sleeping.
    RateLimiter(Algorithm algo, double capacity, double rate, Now now = Clock::now,
                size_t maxUsers = 10000)
        : algo(algo), capacity(capacity), rate(rate), nowProvider(std::move(now)), limit(maxUsers)
    {
        if (!std::isfinite(capacity) || capacity < 1.0 || capacity > std::numeric_limits<int>::max() ||
            std::floor(capacity) != capacity)
            throw std::invalid_argument("Rate limiter capacity must be a positive integer");
        if (!std::isfinite(rate) || rate <= 0.0)
            throw std::invalid_argument("Rate or window duration must be positive and finite");
        if (algo != Algorithm::TOKEN_BUCKET && algo != Algorithm::LEAKY_BUCKET &&
            algo != Algorithm::FIXED_WINDOW)
            throw std::invalid_argument("Unknown rate limiting algorithm");
        if (!limit || !nowProvider)
            throw std::invalid_argument("A clock provider is required");
    }

    bool allowRequest(const std::string &userId)
    {

        std::lock_guard<std::mutex> guard(lock);
        auto now = std::max(last, nowProvider());
        last = now;
        if (!users.count(userId) && users.size() >= limit)
        {
            cleanupAt(now);
            if (users.size() >= limit)
                return false;
        }
        auto &s = users.try_emplace(userId, State{algo == Algorithm::TOKEN_BUCKET ? capacity : 0, now})
                      .first->second;
        double elapsed = std::chrono::duration<double>(now - s.time).count();
        if (algo == Algorithm::FIXED_WINDOW)
        {
            if (elapsed >= rate)
                s = {0, now};
        }
        else
        {
            s.time = now;
            if (algo == Algorithm::TOKEN_BUCKET)
            {
                s.value = std::min(capacity, s.value + elapsed * rate);
                if (s.value < 1)
                    return false;
                --s.value;
                return true;
            }
            s.value = std::max(0.0, s.value - elapsed * rate);
        }
        if (s.value + 1 > capacity)
            return false;
        ++s.value;
        return true;
    }
    size_t cleanup()
    {
        std::lock_guard<std::mutex> guard(lock);
        last = std::max(last, nowProvider());
        return cleanupAt(last);
    }

  private:
    Algorithm algo;
    double capacity, rate;
    Now nowProvider;
    size_t limit;
    std::mutex lock;
    Clock::time_point last = Clock::time_point::min();
    struct State
    {
        double value;
        Clock::time_point time;
    };
    std::unordered_map<std::string, State> users;
    size_t cleanupAt(Clock::time_point now)
    {
        auto before = users.size();
        // A whole recovery interval guarantees that a fresh user has identical allowance.
        for (auto it = users.begin(); it != users.end();)
        {
            double idle = std::chrono::duration<double>(now - it->second.time).count();
            if (algo == Algorithm::FIXED_WINDOW ? idle >= rate : idle * rate >= capacity)
                it = users.erase(it);
            else
                ++it;
        }
        return before - users.size();
    }
};
