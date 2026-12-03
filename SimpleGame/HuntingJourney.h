#pragma once

#include "LevelOneCombat.h"
#include "RegionMemories.h"
#include "QuestCatalog.h"
#include <iomanip>
#include <map>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <utility>

// One live encounter plus compact persistent region facts. Loot follows the player on departure.
class HuntingJourney
{
public:

    using Key = std::pair<std::int64_t, std::int64_t>;

    void Initialize(unsigned worldSeed)
    {
        if (!m_Initialized)
        {
            m_WorldSeed = worldSeed;
            m_Memories.Initialize(worldSeed);
            m_Initialized = true;
        }
    }

    static std::int64_t Divide(std::int64_t value, std::int64_t size)
    {
        return value / size - (value % size < 0 ? 1 : 0);
    }

    static Key TileRegion(std::int64_t x, std::int64_t y)
    {
        return {Divide(x, LevelOneMap::Size), Divide(y, LevelOneMap::Size)};
    }

    static Key StageTwoRegion()
    {
        return {0, 1000000};
    }

    bool StageTwo() const
    {
        return m_Active == StageTwoRegion();
    }

    static Quests::RuinsEvidence EvidenceFrom(const LevelOneCombat& combat)
    {
        if (!combat.initialized || !combat.StageTwo())
        {
            return {};
        }
        return {true, static_cast<unsigned>(combat.SealActive(0)) + combat.SealActive(1),
                combat.bossDefeated};
    }

    Quests::RuinsEvidence RuinsEvidence(const LevelOneCombat& combat) const
    {
        return StageTwo() ? EvidenceFrom(combat) : m_RuinsEvidence;
    }

    bool StageTwoUnlocked(const LevelOneCombat& combat) const
    {
        if (!Away())
        {
            return combat.bossDefeated;
        }
        LevelOneCombat intro;
        std::istringstream archive(m_Intro);
        return !m_Intro.empty() && intro.Read(archive) && intro.bossDefeated;
    }

    bool EnterStageTwo(LevelOneCombat& combat)
    {
        return StageTwoUnlocked(combat) && SelectRegion(combat, StageTwoRegion());
    }

    static bool Expedition(const Key& key)
    {
        // Keep the seven villages and the roads between them in a safe belt.
        return key.second >= 1 || key.second <= -2;
    }

    double LocalX(std::int64_t chunk, double tile) const
    {
        return static_cast<double>(chunk - m_Active.first * 5) * 16 + tile;
    }

    double LocalY(std::int64_t chunk, double tile) const
    {
        return static_cast<double>(chunk - m_Active.second * 5) * 16 + tile;
    }

    double OriginX() const
    {
        return static_cast<double>(m_Active.first * LevelOneMap::Size);
    }

    double OriginY() const
    {
        return static_cast<double>(m_Active.second * LevelOneMap::Size);
    }

    bool Away() const
    {
        return Expedition(m_Active);
    }

    const Key& ActiveRegion() const
    {
        return m_Active;
    }

    std::uint64_t Completed() const
    {
        return m_Completed;
    }

    unsigned RegionSeed(const Key& key) const
    {
        if (key == StageTwoRegion())
        {
            return LevelOneMap::StageTwoSeed;
        }
        if (key == Key{0, 0})
        {
            return m_WorldSeed;
        }
        return RegionMemories::Seed(key, m_WorldSeed);
    }

    RegionMemories& Memories()
    {
        return m_Memories;
    }

    const RegionMemories& Memories() const
    {
        return m_Memories;
    }

    bool CanEnter(const Key& key) const
    {
        return m_Memories.CanEnter(key);
    }

    void RememberCombat(const LevelOneCombat& combat)
    {
        if (!RegionMemories::External(m_Active) || !combat.initialized)
        {
            return;
        }
        unsigned mask = 0;
        for (int arena = 0; arena < LevelOneMap::BossArenaCount; ++arena)
        {
            if (combat.BossArenaDefeated(arena))
            {
                mask |= 1u << arena;
            }
        }
        m_Dirty = m_Memories.Remember(m_Active, mask) || m_Dirty;
        if (m_Memories.CountClear(m_Active))
        {
            if (m_Completed < (std::numeric_limits<std::uint64_t>::max)())
            {
                ++m_Completed;
            }
            m_Dirty = true;
        }
        const auto* record = m_Memories.Find(m_Active);
        m_Counted = record && record->counted;
    }

    void ApplyMemory(LevelOneCombat& combat) const
    {
        const auto* record = m_Memories.Find(m_Active);
        if (record)
        {
            combat.RestoreRegionBosses(record->bosses);
        }
    }

    bool BindCombat(const LevelOneCombat& combat)
    {
        if (!RegionMemories::External(m_Active))
        {
            return true;
        }
        if (!m_Memories.Find(m_Active))
        {
            if (!m_LegacyMemory || !m_Memories.Visit(m_Active) ||
                (m_Counted && (!combat.bossDefeated || m_Completed == 0)))
            {
                return false;
            }
            unsigned mask = 0;
            for (int arena = 0; arena < LevelOneMap::BossArenaCount; ++arena)
            {
                if (combat.BossArenaDefeated(arena))
                {
                    mask |= 1u << arena;
                }
            }
            m_Memories.Remember(m_Active, mask);
            if (combat.bossDefeated && m_Counted)
            {
                m_Memories.CountClear(m_Active);
            }
            RememberCombat(combat);
        }
        const auto& record = *m_Memories.Find(m_Active);
        for (int arena = 0; arena < LevelOneMap::BossArenaCount; ++arena)
        {
            if (combat.BossArenaDefeated(arena) != ((record.bosses & (1u << arena)) != 0))
            {
                return false;
            }
        }
        return record.counted == m_Counted;
    }

    LevelOneMap::Terrain Terrain(std::int64_t x, std::int64_t y)
    {
        const Key key = TileRegion(x, y);
        auto found = m_Maps.find(key);
        if (found == m_Maps.end())
        {
            if (m_Maps.size() >= 9)
            {
                auto oldest = std::min_element(m_Maps.begin(), m_Maps.end(),
                                               [](const auto& a, const auto& b)
                                               {
                                                   return a.second.stamp < b.second.stamp;
                                               });
                m_Maps.erase(oldest);
            }
            found = m_Maps.emplace(key, CachedMap{LevelOneMap(RegionSeed(key), Expedition(key)), 0})
                        .first;
        }
        found->second.stamp = ++m_Stamp;
        return found->second.map.At(static_cast<int>(x - key.first * 80),
                                    static_cast<int>(y - key.second * 80));
    }

    bool Select(LevelOneCombat& combat, std::int64_t cx, std::int64_t cy)
    {
        Initialize(combat.seed);
        const Key raw{Divide(cx, 5), Divide(cy, 5)};
        const Key next = Expedition(raw) ? raw : Key{0, 0};
        return SelectRegion(combat, next == StageTwoRegion() && !StageTwo() ? Key{0, 0} : next);
    }

private:

    bool SelectRegion(LevelOneCombat& combat, const Key& next)
    {
        if (next == m_Active)
        {
            return false;
        }
        if (!CanEnter(next))
        {
            return false;
        }
        RememberCombat(combat);
        LevelOneCombat replacement;
        if (!Away())
        {
            std::ostringstream archive;
            archive << std::setprecision(17);
            combat.Write(archive);
            m_Intro = archive.str();
        }
        else if (StageTwo())
        {
            std::ostringstream archive;
            archive << std::setprecision(17);
            combat.Write(archive);
            m_StageTwoArchive = archive.str();
            m_RuinsEvidence = EvidenceFrom(combat);
        }
        else
        {
            for (const auto& drop : combat.drops)
            {
                m_Pending[static_cast<std::size_t>(drop.kind)] += drop.value;
            }
        }
        if (next == Key{0, 0} && !m_Intro.empty())
        {
            std::istringstream archive(m_Intro);
            if (!replacement.Read(archive))
            {
                throw std::runtime_error("Invalid preserved introductory region");
            }
        }
        if (next == StageTwoRegion() && !m_StageTwoArchive.empty())
        {
            std::istringstream archive(m_StageTwoArchive);
            if (!replacement.Read(archive, true))
            {
                throw std::runtime_error("Invalid stage two archive");
            }
        }
        replacement.seed = RegionSeed(next);
        replacement.CopyProgressFrom(combat);
        combat = std::move(replacement);
        m_Active = next;
        m_Counted = StageTwo() && m_StageTwoCounted;
        if (RegionMemories::External(next))
        {
            m_Memories.Visit(next);
            m_Counted = m_Memories.Find(next)->counted;
        }
        m_Dirty = true;
        return true;
    }

public:

    void CollectProgress(LevelOneCombat& combat, const LevelOneMap& map, double x, double y)
    {
        RememberCombat(combat);
        if (StageTwo() && combat.bossDefeated && !m_Counted)
        {
            if (!m_StageTwoCounted)
            {
                if (m_Completed < (std::numeric_limits<std::uint64_t>::max)())
                {
                    ++m_Completed;
                }
                m_StageTwoCounted = true;
            }
            m_Counted = true;
            m_Dirty = true;
        }
        if (!map.CombatArea(x, y))
        {
            return;
        }
        for (std::size_t i = 0; i < m_Pending.size(); ++i)
        {
            if (m_Pending[i] > 0)
            {
                combat.RecoverLoot(x, y, static_cast<LevelOneCombat::DropKind>(i), m_Pending[i]);
                m_Pending[i] = 0;
                m_Dirty = true;
            }
        }
    }

    bool TakeDirty()
    {
        const bool dirty = m_Dirty;
        m_Dirty = false;
        return dirty;
    }

    HuntingJourney SnapshotForSave() const
    {
        HuntingJourney snapshot;
        snapshot.m_Initialized = m_Initialized;
        snapshot.m_WorldSeed = m_WorldSeed;
        snapshot.m_Active = m_Active;
        snapshot.m_Completed = m_Completed;
        snapshot.m_Counted = m_Counted;
        snapshot.m_Pending = m_Pending;
        snapshot.m_Intro = m_Intro;
        snapshot.m_StageTwoArchive = m_StageTwoArchive;
        snapshot.m_StageTwoCounted = m_StageTwoCounted;
        snapshot.m_RuinsEvidence = m_RuinsEvidence;
        snapshot.m_Memories = m_Memories.SnapshotForSave();
        // Generated navigation/terrain maps are disposable and are not written by Write().
        return snapshot;
    }

    void Write(std::ostream& out) const
    {
        out << "HUNTING_JOURNEY_V4 " << m_Initialized << ' ' << m_WorldSeed << ' ' << m_Active.first
            << ' ' << m_Active.second << ' ' << m_Completed << ' ' << m_Counted;
        for (const double value : m_Pending)
        {
            out << ' ' << value;
        }
        out << '\n' << m_Intro.size() << '\n' << m_Intro << '\n';
        out << m_StageTwoArchive.size() << '\n'
            << m_StageTwoArchive << '\n'
            << m_StageTwoCounted << '\n';
        m_Memories.Write(out);
    }

    bool Read(std::istream& in)
    {
        HuntingJourney loaded;
        std::string marker;
        if (!(in >> marker >> loaded.m_Initialized >> loaded.m_WorldSeed >> loaded.m_Active.first >>
              loaded.m_Active.second >> loaded.m_Completed >> loaded.m_Counted) ||
            (marker != "HUNTING_JOURNEY_V1" && marker != "HUNTING_JOURNEY_V2" &&
             marker != "HUNTING_JOURNEY_V3" && marker != "HUNTING_JOURNEY_V4") ||
            !loaded.m_Initialized || loaded.m_Active.first < -200000000000LL ||
            loaded.m_Active.first > 200000000000LL || loaded.m_Active.second < -200000000000LL ||
            loaded.m_Active.second > 200000000000LL ||
            (!loaded.Away() && loaded.m_Active != Key{0, 0}))
        {
            return false;
        }
        loaded.m_Memories.Initialize(loaded.m_WorldSeed);
        loaded.m_LegacyMemory = marker != "HUNTING_JOURNEY_V4";
        for (std::size_t i = 0; i < (marker == "HUNTING_JOURNEY_V1" ? 3u : 5u); ++i)
        {
            double& value = loaded.m_Pending[i];
            if (!(in >> value) || !std::isfinite(value) || value < 0 || value > 1e100 ||
                (i >= 3 && std::floor(value) != value))
            {
                return false;
            }
        }
        std::size_t bytes = 0;
        if (!(in >> bytes) || bytes > 262144 || in.get() != '\n')
        {
            return false;
        }
        loaded.m_Intro.resize(bytes);
        if ((bytes && !in.read(&loaded.m_Intro[0], static_cast<std::streamsize>(bytes))) ||
            in.get() != '\n')
        {
            return false;
        }
        if (marker == "HUNTING_JOURNEY_V3" || marker == "HUNTING_JOURNEY_V4")
        {
            std::size_t length = 0;
            if (!(in >> length) || length > 262144 || in.get() != '\n')
            {
                return false;
            }
            loaded.m_StageTwoArchive.resize(length);
            if ((length &&
                 !in.read(&loaded.m_StageTwoArchive[0], static_cast<std::streamsize>(length))) ||
                in.get() != '\n')
            {
                return false;
            }
            if (!(in >> loaded.m_StageTwoCounted))
            {
                return false;
            }
            if (length)
            {
                LevelOneCombat stage;
                std::istringstream archive(loaded.m_StageTwoArchive);
                if (!stage.Read(archive, true) || !stage.StageTwo() || !stage.Wilderness())
                {
                    return false;
                }
                loaded.m_RuinsEvidence = EvidenceFrom(stage);
            }
        }
        if (!loaded.m_Intro.empty())
        {
            LevelOneCombat intro;
            std::istringstream archive(loaded.m_Intro);
            if (!intro.Read(archive) || intro.seed != loaded.m_WorldSeed || intro.Wilderness() ||
                (loaded.StageTwo() && !intro.bossDefeated))
            {
                return false;
            }
        }
        if (loaded.Away() && loaded.m_Intro.empty())
        {
            return false;
        }
        if (marker == "HUNTING_JOURNEY_V4")
        {
            if (!loaded.m_Memories.Read(in, loaded.m_WorldSeed))
            {
                return false;
            }
            std::uint64_t counted = loaded.m_StageTwoCounted ? 1u : 0u;
            for (std::size_t i = 0; i < loaded.m_Memories.Count(); ++i)
            {
                counted += loaded.m_Memories.At(i)->counted;
            }
            if (counted > loaded.m_Completed || (RegionMemories::External(loaded.m_Active) &&
                                                 !loaded.m_Memories.Find(loaded.m_Active)))
            {
                return false;
            }
        }
        *this = std::move(loaded);
        return true;
    }

private:

    struct CachedMap
    {
        LevelOneMap map;
        std::uint64_t stamp;
    };

    bool m_Initialized = false, m_Counted = false, m_Dirty = false, m_StageTwoCounted = false;
    unsigned m_WorldSeed = 0;
    Key m_Active{0, 0};
    std::uint64_t m_Completed = 0, m_Stamp = 0;
    std::array<double, 5> m_Pending{{0, 0, 0, 0, 0}};
    std::string m_Intro, m_StageTwoArchive;
    Quests::RuinsEvidence m_RuinsEvidence;
    std::map<Key, CachedMap> m_Maps;
    RegionMemories m_Memories;
    bool m_LegacyMemory = false;
};
