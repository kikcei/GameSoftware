#pragma once

#include "WorldStories.h"
#include <algorithm>
#include <cmath>
#include <istream>
#include <map>
#include <ostream>
#include <string>
#include <utility>
#include <vector>

// Sparse undirected relationships. IDs survive migration; no full population-pair scan is needed.
class NpcBonds
{
public:

    struct Bond
    {
        int affinity = 0;
        unsigned meetings = 0;
        double lastMeeting = 0;
        bool reconciled = false;
    };

    using Key = std::pair<unsigned, unsigned>;

    void Initialize()
    {
        for (const auto& story : WorldStories::Catalog())
        {
            const auto inserted = edges.emplace(Pair(story.giver, story.partner), Bond{-6});
            if (inserted.second)
            {
                Index(inserted.first->first);
            }
        }
    }

    void Advance(double dt)
    {
        if (std::isfinite(dt) && dt > 0)
        {
            elapsed = (std::min)(1e12, elapsed + dt);
        }
    }

    const Bond* Find(unsigned first, unsigned second) const
    {
        const auto found = edges.find(Pair(first, second));
        return found == edges.end() ? nullptr : &found->second;
    }

    const std::map<Key, Bond>& All() const
    {
        return edges;
    }

    std::vector<std::pair<unsigned, int>> Neighbors(unsigned id) const
    {
        std::vector<std::pair<unsigned, int>> result;
        const auto found = neighborsById.find(id);
        if (found == neighborsById.end())
        {
            return result;
        }
        result.reserve(found->second.size());
        for (const unsigned other : found->second)
        {
            result.emplace_back(other, Find(id, other)->affinity);
        }
        return result;
    }

    static const char* Label(int affinity)
    {
        return affinity <= -5 ? "갈등" : affinity >= 6 ? "협력" : "알아가는 사이";
    }

    bool Meet(unsigned first, int firstPersonality, unsigned second, int secondPersonality)
    {
        if (first == second)
        {
            return false;
        }
        auto found = edges.find(Pair(first, second));
        if (found == edges.end())
        {
            if (edges.size() >= 512 || Degree(first) >= 4 || Degree(second) >= 4)
            {
                return false;
            }
            found = edges.emplace(Pair(first, second), Bond{}).first;
            Index(found->first);
        }
        auto& bond = found->second;
        if (bond.meetings && elapsed - bond.lastMeeting < 60)
        {
            return false;
        }
        bond.meetings = (std::min)(1000000u, bond.meetings + 1);
        bond.lastMeeting = elapsed;
        // Unresolved story conflicts need the player's mediation, not repeated proximity.
        const auto* story = WorldStories::ForResident(first);
        const bool unresolved =
            story && Pair(story->giver, story->partner) == found->first && !bond.reconciled;
        if (!unresolved)
        {
            bond.affinity =
                (std::min)(20, bond.affinity + (firstPersonality == secondPersonality ? 2 : 1));
        }
        return true;
    }

    bool Reconcile(int village)
    {
        const auto* story = WorldStories::At(village);
        if (!story)
        {
            return false;
        }
        auto found = edges.find(Pair(story->giver, story->partner));
        if (found == edges.end() || found->second.reconciled)
        {
            return false;
        }
        found->second.affinity = (std::max)(6, (std::min)(20, found->second.affinity + 12));
        found->second.reconciled = true;
        return true;
    }

    void Write(std::ostream& out) const
    {
        out << "NPC_BONDS_V1 " << elapsed << ' ' << edges.size() << '\n';
        for (const auto& edge : edges)
        {
            const auto& bond = edge.second;
            out << edge.first.first << ' ' << edge.first.second << ' ' << bond.affinity << ' '
                << bond.meetings << ' ' << bond.lastMeeting << ' ' << bond.reconciled << '\n';
        }
    }

    bool Read(std::istream& in, std::size_t residents)
    {
        NpcBonds loaded;
        std::string marker;
        std::size_t count = 0;
        if (!(in >> marker >> loaded.elapsed >> count) || marker != "NPC_BONDS_V1" ||
            !std::isfinite(loaded.elapsed) || loaded.elapsed < 0 || loaded.elapsed > 1e12 ||
            count < WorldStories::Catalog().size() || count > 512)
        {
            return false;
        }
        for (std::size_t i = 0; i < count; ++i)
        {
            Key key;
            Bond bond;
            if (!(in >> key.first >> key.second >> bond.affinity >> bond.meetings >>
                  bond.lastMeeting >> bond.reconciled) ||
                key.first >= key.second || key.second >= residents || bond.affinity < -20 ||
                bond.affinity > 20 || bond.meetings > 1000000 || !std::isfinite(bond.lastMeeting) ||
                bond.lastMeeting < 0 || bond.lastMeeting > loaded.elapsed ||
                (!bond.meetings && bond.lastMeeting != 0) || loaded.Degree(key.first) >= 4 ||
                loaded.Degree(key.second) >= 4 || !loaded.edges.emplace(key, bond).second)
            {
                return false;
            }
            loaded.Index(key);
            const auto* story = WorldStories::ForResident(key.first);
            const bool featured = story && Pair(story->giver, story->partner) == key;
            if ((bond.reconciled && (!featured || bond.affinity < 6)) ||
                (featured && !bond.reconciled && bond.affinity != -6) ||
                (!featured && (!bond.meetings || bond.affinity < 1)))
            {
                return false;
            }
        }
        for (const auto& story : WorldStories::Catalog())
        {
            if (!loaded.Find(story.giver, story.partner))
            {
                return false;
            }
        }
        *this = std::move(loaded);
        return true;
    }

private:

    double elapsed = 0;
    std::map<Key, Bond> edges;
    std::map<unsigned, std::vector<unsigned>> neighborsById;

    static Key Pair(unsigned first, unsigned second)
    {
        return first < second ? Key{first, second} : Key{second, first};
    }

    unsigned Degree(unsigned id) const
    {
        const auto found = neighborsById.find(id);
        return found == neighborsById.end() ? 0u : static_cast<unsigned>(found->second.size());
    }

    void Index(const Key& key)
    {
        neighborsById[key.first].push_back(key.second);
        neighborsById[key.second].push_back(key.first);
    }
};
