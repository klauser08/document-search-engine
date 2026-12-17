#pragma once

#include <list>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <utility>

// LRU Cache using unordered_map + list
// front of list = most recently used, back = least recently used
// map stores key -> iterator so we can jump to that node in O(1)

#include <mutex>
template <class Value> class Cache
{
  public:
    explicit Cache(int capacity) : capacity(capacity)
    {
        if (capacity <= 0)
            throw std::invalid_argument("Cache capacity must be positive");
    }

    // Stored iterators belong to this instance and must not be copied.
    Cache(const Cache &) = delete;
    Cache &operator=(const Cache &) = delete;

    // returns true if found, fills value with cached result
    bool get(const std::string &key, Value &value)
    {
        std::lock_guard<std::mutex> guard(lock);
        auto it = lookup.find(key);

        if (it == lookup.end())
        {
            ++misses;
            return false;
        }
        ++hits;

        // move to front since this was just used
        items.splice(items.begin(), items, it->second);

        value = it->second->second;
        return true;
    }

    void put(const std::string &key, const Value &value)
    {
        std::lock_guard<std::mutex> guard(lock);
        auto it = lookup.find(key);

        if (it != lookup.end())
        {
            it->second->second = value;
            items.splice(items.begin(), items, it->second);
            return;
        }

        // cache full -> remove least recently used (back of list)
        if ((int)items.size() >= capacity)
        {
            const auto &last = items.back();
            lookup.erase(last.first);
            items.pop_back();
        }

        items.push_front({key, value});
        try
        {
            lookup.emplace(key, items.begin());
        }
        catch (...)
        {
            items.pop_front();
            throw;
        }
    }

    std::pair<size_t, size_t> stats()
    {
        std::lock_guard<std::mutex> guard(lock);
        return {hits, misses};
    }

  private:
    std::mutex lock;
    size_t hits = 0, misses = 0;
    int capacity;
    std::list<std::pair<std::string, Value>> items;
    std::unordered_map<std::string, typename std::list<std::pair<std::string, Value>>::iterator> lookup;
};

using LRUCache = Cache<std::string>;
