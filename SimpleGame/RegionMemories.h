#pragma once

#include "RpgProgress.h"
#include "LevelOneMap.h"
#include <algorithm>
#include <cstdint>
#include <istream>
#include <map>
#include <ostream>
#include <string>
#include <utility>
#include <vector>

// Compact, non-evicting facts. Combat objects and generated terrain are never archived per region.
class RegionMemories
{
public:

    using Key = std::pair<std::int64_t, std::int64_t>;
    enum class Phase
    {
        Unrestored,
        Beacon,
        Request,
        Delivery,
        Settled
    };
    enum class Result
    {
        Restored,
        Helped,
        ReturnLater,
        NeedBoss,
        NeedMaterials,
        Settled,
        Delivery,
        Missing
    };

    struct Record
    {
        Key region;
        unsigned visits = 1, bosses = 0;
        Phase phase = Phase::Unrestored;
        bool counted = false;
    };

    static constexpr std::size_t Limit = 4096;

    static std::string Id(const Key& key)
    {
        return "region/" + std::to_string(key.first) + "/" + std::to_string(key.second);
    }

    static bool External(const Key& key)
    {
        return (key.second >= 1 || key.second <= -2) && key != Key{0, 1000000};
    }

    static unsigned Seed(const Key& key, unsigned worldSeed)
    {
        std::uint64_t bits = static_cast<std::uint64_t>(key.first) * 0x9e3779b97f4a7c15ULL ^
                             static_cast<std::uint64_t>(key.second) * 0xbf58476d1ce4e5b9ULL ^
                             worldSeed;
        bits = (bits ^ (bits >> 30)) * 0xbf58476d1ce4e5b9ULL;
        bits = (bits ^ (bits >> 27)) * 0x94d049bb133111ebULL;
        return static_cast<unsigned>(bits ^ (bits >> 31));
    }

    void Initialize(unsigned seed)
    {
        worldSeed = seed;
    }

    std::size_t Count() const
    {
        return records.size();
    }

    std::size_t TrackedIndex() const
    {
        return tracked;
    }

    const Record* At(std::size_t index) const
    {
        return index < records.size() ? &records[index] : nullptr;
    }

    const Record* Tracked() const
    {
        return At(tracked);
    }

    const Record* Find(const Key& key) const
    {
        const auto found = indices.find(key);
        return found == indices.end() ? nullptr : &records[found->second];
    }

    std::size_t IndexOf(const Key& key) const
    {
        const auto found = indices.find(key);
        return found == indices.end() ? Count() : found->second;
    }

    bool CanEnter(const Key& key) const
    {
        return !External(key) || Find(key) || Count() < Limit;
    }

    bool Visit(const Key& key)
    {
        if (!External(key) || !CanEnter(key))
        {
            return false;
        }
        const auto found = indices.find(key);
        if (found == indices.end())
        {
            const std::size_t index = records.size();
            records.push_back(Record{key});
            indices.emplace(key, index);
        }
        else
        {
            auto& record = records[found->second];
            record.visits = (std::min)(1000000u, record.visits + 1);
            if (record.phase == Phase::Beacon)
            {
                record.phase = Phase::Request;
            }
        }
        return true;
    }

    bool Track(std::size_t index)
    {
        if (index >= Count() || index == tracked)
        {
            return false;
        }
        tracked = index;
        return true;
    }

    bool Remember(const Key& key, unsigned mask)
    {
        auto* record = Mutable(key);
        if (!record || mask > 7 || (record->bosses | mask) == record->bosses)
        {
            return false;
        }
        record->bosses |= mask;
        return true;
    }

    bool CountClear(const Key& key)
    {
        auto* record = Mutable(key);
        if (!record || record->bosses != 7 || record->counted)
        {
            return false;
        }
        record->counted = true;
        return true;
    }

    unsigned Kind(const Key& key) const
    {
        return Seed(key, worldSeed) % 3;
    }

    int Destination(const Key& key) const
    {
        return static_cast<int>(Seed(key, worldSeed) % WorldStories::VillageCount);
    }

    static const char* PhaseName(Phase phase)
    {
        const char* names[] = {"신호대 복구 전", "다시 방문하면 후속 요청", "방문객의 요청",
                               "마을에 결과 전달", "공동 야영지 정착"};
        return names[static_cast<unsigned>(phase)];
    }

    const char* EventName(const Key& key) const
    {
        const char* names[] = {"채집가의 씨앗 보관소", "학자의 숲 기록", "전령의 교류 거점"};
        return names[Kind(key)];
    }

    unsigned Experience(const Key& key) const
    {
        return 30 + Kind(key) * 10;
    }

    unsigned Coins(const Key& key) const
    {
        return 20 + Kind(key) * 5;
    }

    std::string BossSummary(const Record& record) const
    {
        std::string result = "보스 기록: ";
        for (int arena = 0; arena < LevelOneMap::BossArenaCount; ++arena)
        {
            if (arena)
            {
                result += " / ";
            }
            result += std::string(LevelOneMap::BossArena(arena).name) +
                      (record.bosses & (1u << arena) ? " 처치" : " 미처치");
        }
        return result;
    }

    std::string Objective(const Record& record) const
    {
        switch (record.phase)
        {
        case Phase::Unrestored:
            return "지역 (40,40) E 메뉴: 약초3·정수1로 신호대 복구";
        case Phase::Beacon:
            return "다른 지역으로 떠난 뒤 이곳에 다시 방문하세요.";
        case Phase::Request:
            return std::string(LevelOneMap::BossArena(static_cast<int>(Kind(record.region))).name) +
                   " 처치 기록 확인 후 신호대 E / " +
                   (Kind(record.region) == 0   ? "약초4 필요"
                    : Kind(record.region) == 1 ? "정수2 필요"
                                               : "전령의 편지 회수");
        case Phase::Delivery:
            return "O 탐험 기록: 지정 마을의 우체국/게시판에서 결과 전달";
        default:
            return "복구한 신호대와 방문객의 공동 야영지가 남아 있습니다.";
        }
    }

    Result CheckInteraction(const Key& key, const RpgProgress& player) const
    {
        const auto* record = Find(key);
        if (!record)
        {
            return Result::Missing;
        }
        if (record->phase == Phase::Beacon)
        {
            return Result::ReturnLater;
        }
        if (record->phase == Phase::Delivery)
        {
            return Result::Delivery;
        }
        if (record->phase == Phase::Settled)
        {
            return Result::Settled;
        }
        const bool restoring = record->phase == Phase::Unrestored;
        if (!restoring && !(record->bosses & (1u << Kind(key))))
        {
            return Result::NeedBoss;
        }
        const unsigned herbs = restoring ? 3u : Kind(key) == 0 ? 4u : 0u;
        const unsigned essence = restoring ? 1u : Kind(key) == 1 ? 2u : 0u;
        if (!player.CanSpendMaterials(herbs, essence))
        {
            return Result::NeedMaterials;
        }
        return restoring ? Result::Restored : Result::Helped;
    }

    Result Interact(const Key& key, RpgProgress& player)
    {
        const auto result = CheckInteraction(key, player);
        if (result != Result::Restored && result != Result::Helped)
        {
            return result;
        }
        auto* record = Mutable(key);
        const bool restoring = result == Result::Restored;
        const unsigned herbs = restoring ? 3u : Kind(key) == 0 ? 4u : 0u;
        const unsigned essence = restoring ? 1u : Kind(key) == 1 ? 2u : 0u;
        if (!player.SpendMaterials(herbs, essence))
        {
            return Result::NeedMaterials;
        }
        record->phase = restoring ? Phase::Beacon : Phase::Delivery;
        tracked = indices.find(key)->second;
        return restoring ? Result::Restored : Result::Helped;
    }

    bool CanReport(std::size_t index, int village, const RpgProgress& player) const
    {
        const auto* record = At(index);
        return record && record->phase == Phase::Delivery &&
               village == Destination(record->region) &&
               player.CanGrantCoins(Coins(record->region));
    }

    bool Report(std::size_t index, int village, RpgProgress& player, unsigned& experience)
    {
        if (!CanReport(index, village, player))
        {
            return false;
        }
        auto& record = records[index];
        if (!player.GrantCoins(Coins(record.region)))
        {
            return false;
        }
        record.phase = Phase::Settled;
        experience = Experience(record.region);
        return true;
    }

    void Write(std::ostream& out) const
    {
        out << "REGION_MEMORIES_V1 " << Count() << ' ' << tracked << '\n';
        for (const auto& record : records)
        {
            out << record.region.first << ' ' << record.region.second << ' ' << record.visits << ' '
                << record.bosses << ' ' << static_cast<unsigned>(record.phase) << ' '
                << record.counted << '\n';
        }
    }

    bool Read(std::istream& in, unsigned seed)
    {
        RegionMemories loaded;
        loaded.Initialize(seed);
        std::string marker;
        std::size_t count = 0;
        if (!(in >> marker >> count >> loaded.tracked) || marker != "REGION_MEMORIES_V1" ||
            count > Limit || (count ? loaded.tracked >= count : loaded.tracked != 0))
        {
            return false;
        }
        for (std::size_t i = 0; i < count; ++i)
        {
            Record record;
            unsigned phase = 0;
            if (!(in >> record.region.first >> record.region.second >> record.visits >>
                  record.bosses >> phase >> record.counted) ||
                !External(record.region) || record.region.first < -200000000000LL ||
                record.region.first > 200000000000LL || record.region.second < -200000000000LL ||
                record.region.second > 200000000000LL || record.visits < 1 ||
                record.visits > 1000000 || record.bosses > 7 || phase > 4 ||
                (phase >= 2 && record.visits < 2) || (record.counted && record.bosses != 7) ||
                (record.bosses == 7 && !record.counted) ||
                (phase >= 3 && !(record.bosses & (1u << loaded.Kind(record.region)))) ||
                !loaded.indices.emplace(record.region, i).second)
            {
                return false;
            }
            record.phase = static_cast<Phase>(phase);
            loaded.records.push_back(record);
        }
        *this = std::move(loaded);
        return true;
    }

    RegionMemories SnapshotForSave() const
    {
        RegionMemories snapshot;
        snapshot.worldSeed = worldSeed;
        snapshot.tracked = tracked;
        snapshot.records = records;
        return snapshot;
    }

private:

    unsigned worldSeed = 0;
    std::size_t tracked = 0;
    std::vector<Record> records;
    std::map<Key, std::size_t> indices;

    Record* Mutable(const Key& key)
    {
        const auto found = indices.find(key);
        return found == indices.end() ? nullptr : &records[found->second];
    }
};
