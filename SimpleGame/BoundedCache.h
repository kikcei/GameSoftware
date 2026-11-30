#pragma once

#include <cstddef>
#include <list>
#include <map>
#include <utility>

// LRU storage for immutable derived data. References remain valid until the next Store().
// Payload bytes are supplied by the caller; entry count also bounds container/key overhead.
template <typename Key, typename Value> class BoundedCache
{
public:

    BoundedCache(std::size_t entryLimit, std::size_t byteLimit)
        : entryLimit(entryLimit), byteLimit(byteLimit)
    {
    }

    BoundedCache(const BoundedCache&) = delete;
    BoundedCache& operator=(const BoundedCache&) = delete;

    const Value* Find(const Key& key)
    {
        const auto found = entries.find(key);
        if (found == entries.end())
        {
            return nullptr;
        }
        recent.splice(recent.begin(), recent, found->second.position);
        return &found->second.value;
    }

    const Value& Store(const Key& key, Value value, std::size_t bytes)
    {
        const auto previous = entries.find(key);
        if (previous != entries.end())
        {
            usedBytes -= previous->second.bytes;
            recent.erase(previous->second.position);
            entries.erase(previous);
        }
        if (!entryLimit || bytes > byteLimit)
        {
            // An unusually large item is usable without growing the retained cache.
            uncached = std::move(value);
            uncachedBytes = bytes;
            return uncached;
        }
        uncached = Value();
        uncachedBytes = 0;
        while (!entries.empty() && (entries.size() >= entryLimit || bytes > byteLimit - usedBytes))
        {
            const auto oldest = entries.find(recent.back());
            usedBytes -= oldest->second.bytes;
            entries.erase(oldest);
            recent.pop_back();
        }
        recent.push_front(key);
        try
        {
            const auto inserted =
                entries.emplace(key, Entry{std::move(value), bytes, recent.begin()});
            usedBytes += bytes;
            return inserted.first->second.value;
        }
        catch (...)
        {
            recent.pop_front();
            throw;
        }
    }

    std::size_t Bytes() const
    {
        return usedBytes + uncachedBytes;
    }

private:

    struct Entry
    {
        Value value;
        std::size_t bytes;
        typename std::list<Key>::iterator position;
    };

    std::size_t entryLimit, byteLimit, usedBytes = 0, uncachedBytes = 0;
    std::list<Key> recent;
    std::map<Key, Entry> entries;
    Value uncached;
};
