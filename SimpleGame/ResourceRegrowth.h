#pragma once

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <istream>
#include <map>
#include <ostream>
#include <set>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

// Historical collection stays in LegacyState. Only live cooldowns and world time live here.
class ResourceRegrowth
{
public:

    using Key = std::tuple<std::int64_t, std::int64_t, int>;
    enum class Kind
    {
        Herb,
        Essence
    };

    struct Changes
    {
        unsigned baselineReady = 0;
        std::vector<Key> matured;
    };

    static std::size_t Capacity()
    {
        return 8192;
    }

    static double ClockLimit()
    {
        return 1e12;
    }

    static double Delay(Kind kind)
    {
        return kind == Kind::Herb ? 180. : 360.;
    }

    double Elapsed() const
    {
        return m_Elapsed;
    }

    std::size_t CoolingCount() const
    {
        return m_Cooldowns.size();
    }

    double Remaining(const Key& key, Kind kind) const
    {
        const auto found = m_Cooldowns.find(key);
        // V1–V20 depleted nodes share a grace period; their historical records are never erased.
        const double due = found == m_Cooldowns.end() ? Delay(kind) : found->second;
        return due > m_Elapsed ? due - m_Elapsed : 0;
    }

    bool Ready(const Key& key, Kind kind) const
    {
        return Remaining(key, kind) <= 0;
    }

    bool CanSchedule(const Key& key, Kind kind) const
    {
        const auto bound = 1000000000000LL;
        return (kind == Kind::Herb || kind == Kind::Essence) && std::get<0>(key) >= -bound &&
               std::get<0>(key) <= bound && std::get<1>(key) >= -bound &&
               std::get<1>(key) <= bound && std::get<2>(key) >= 0 && std::get<2>(key) < 256 &&
               m_Cooldowns.size() < Capacity() && !m_Cooldowns.count(key) &&
               m_Elapsed <= ClockLimit() - Delay(kind);
    }

    bool Schedule(const Key& key, Kind kind)
    {
        if (!CanSchedule(key, kind))
        {
            return false;
        }
        const double due = m_Elapsed + Delay(kind);
        m_Cooldowns.emplace(key, due);
        m_Due.emplace(due, key);
        return true;
    }

    void Cancel(const Key& key)
    {
        const auto found = m_Cooldowns.find(key);
        if (found == m_Cooldowns.end())
        {
            return;
        }
        const auto range = m_Due.equal_range(found->second);
        for (auto it = range.first; it != range.second; ++it)
        {
            if (it->second == key)
            {
                m_Due.erase(it);
                break;
            }
        }
        m_Cooldowns.erase(found);
    }

    Changes Advance(float dt)
    {
        Changes changes;
        if (!std::isfinite(dt) || dt <= 0)
        {
            return changes;
        }
        const double previous = m_Elapsed, next = m_Elapsed + dt;
        m_Elapsed = next < ClockLimit() ? next : ClockLimit();
        if (previous < Delay(Kind::Herb) && m_Elapsed >= Delay(Kind::Herb))
        {
            changes.baselineReady |= 1u;
        }
        if (previous < Delay(Kind::Essence) && m_Elapsed >= Delay(Kind::Essence))
        {
            changes.baselineReady |= 2u;
        }
        while (!m_Due.empty() && m_Due.begin()->first <= m_Elapsed)
        {
            const auto key = m_Due.begin()->second;
            changes.matured.push_back(key);
            m_Cooldowns.erase(key);
            m_Due.erase(m_Due.begin());
        }
        return changes;
    }

    ResourceRegrowth SnapshotForSave() const
    {
        ResourceRegrowth snapshot;
        snapshot.m_Elapsed = m_Elapsed;
        snapshot.m_Cooldowns = m_Cooldowns;
        // The expiry index is derived, has no saved ownership and is not needed by the writer.
        return snapshot;
    }

    void Write(std::ostream& out) const
    {
        out << "RESOURCE_REGROWTH_V1 " << m_Elapsed << ' ' << m_Cooldowns.size() << '\n';
        for (const auto& entry : m_Cooldowns)
        {
            out << std::get<0>(entry.first) << ' ' << std::get<1>(entry.first) << ' '
                << std::get<2>(entry.first) << ' ' << entry.second << '\n';
        }
    }

    bool Read(std::istream& in, const std::set<Key>& history)
    {
        ResourceRegrowth loaded;
        std::string marker;
        std::size_t count = 0;
        if (!(in >> marker >> loaded.m_Elapsed >> count) || marker != "RESOURCE_REGROWTH_V1" ||
            !std::isfinite(loaded.m_Elapsed) || loaded.m_Elapsed < 0 ||
            loaded.m_Elapsed > ClockLimit() || count > Capacity())
        {
            return false;
        }
        std::set<Key> seen;
        for (std::size_t i = 0; i < count; ++i)
        {
            std::int64_t cx = 0, cy = 0;
            int tile = 0;
            double due = 0;
            if (!(in >> cx >> cy >> tile >> due))
            {
                return false;
            }
            const Key key{cx, cy, tile};
            if (!std::isfinite(due) || due < Delay(Kind::Herb) || due > ClockLimit() ||
                due > loaded.m_Elapsed + Delay(Kind::Essence) || !history.count(key) ||
                !seen.insert(key).second)
            {
                return false;
            }
            if (due > loaded.m_Elapsed)
            {
                loaded.m_Cooldowns.emplace(key, due);
                loaded.m_Due.emplace(due, key);
            }
        }
        *this = std::move(loaded);
        return true;
    }

private:

    double m_Elapsed = 0;
    std::map<Key, double> m_Cooldowns;
    std::multimap<double, Key> m_Due;
};
