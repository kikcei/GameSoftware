#pragma once

#include "LegacyState.h"
#include "LevelOneMap.h"
#include "BossJournal.h"
#include <cmath>
#include <cstddef>
#include <string>

// A short-lived read-only view. Construct again after movement or a state-changing action.
// It owns no game state, saved fields, renderer resources or cached destinations.
class WorldServices
{
public:

    WorldServices(const LegacyState& state, const LevelOneMap& map, double worldX, double worldY,
                  double combatX, double combatY)
        : legacy(state), farmingMap(map), m_WorldX(worldX), m_WorldY(worldY), m_CombatX(combatX),
          m_CombatY(combatY)
    {
    }

    const LegacyState& State() const
    {
        return legacy;
    }

    double WorldX() const
    {
        return m_WorldX;
    }

    double WorldY() const
    {
        return m_WorldY;
    }

    double CombatX() const
    {
        return m_CombatX;
    }

    double CombatY() const
    {
        return m_CombatY;
    }

    bool InHunting() const
    {
        return farmingMap.CombatArea(CombatX(), CombatY());
    }

    struct QuestDestination
    {
        bool valid = false;
        double x = 0, y = 0;
        std::string name;
    };

    bool NearAlchemyBench() const
    {
        return std::hypot(WorldX() - 23, WorldY() - 7) <= 2.2 ||
               std::hypot(WorldX() - 30, WorldY() - 7) <= 2.2;
    }

    int ShopVillage() const
    {
        if (std::hypot(WorldX() - 30, WorldY() - 7) <= 2.2)
        {
            return 0;
        }
        for (int village = 0; village < VillageSociety::VillageCount; ++village)
        {
            const auto post = VillageSociety::PostOffice(village);
            if (std::hypot(WorldX() - post.x, WorldY() - post.y) <= 2.4)
            {
                return village;
            }
        }
        return -1;
    }

    bool NearQuestStation() const
    {
        const auto post = VillageSociety::PostOffice(0);
        return std::hypot(WorldX() - 10, WorldY() - 13) <= 2.2 ||
               std::hypot(WorldX() - post.x, WorldY() - post.y) <= 2.2;
    }

    bool NearQuestContact() const
    {
        if (NearQuestStation())
        {
            return true;
        }
        const auto* resident = legacy.society.FindResident(RpgProgress::GiverId);
        return resident &&
               std::hypot(WorldX() - resident->position.x, WorldY() - resident->position.y) <= 2.4;
    }

    int RegionalQuestVillage() const
    {
        if (NearQuestStation())
        {
            return 0;
        }
        for (int village = 0; village < VillageSociety::VillageCount; ++village)
        {
            const auto post = VillageSociety::PostOffice(village);
            if (std::hypot(WorldX() - post.x, WorldY() - post.y) <= 2.4)
            {
                return village;
            }
        }
        return -1;
    }

    QuestDestination RegionTarget(std::size_t index) const
    {
        const auto& memories = legacy.journey.Memories();
        const auto* record = memories.At(index);
        if (!record)
        {
            return {};
        }
        if (record->phase == RegionMemories::Phase::Delivery)
        {
            const int village = memories.Destination(record->region);
            const auto post = VillageSociety::PostOffice(village);
            return {true, post.x, post.y,
                    std::string(VillageSociety::Name(village)) + " 우체국 / O 결과 전달"};
        }
        return {true, static_cast<double>(record->region.first * LevelOneMap::Size) + 40,
                static_cast<double>(record->region.second * LevelOneMap::Size) + 40,
                std::string(memories.EventName(record->region)) + " 신호대 / " +
                    RegionMemories::PhaseName(record->phase)};
    }

    std::string RegionDirection(std::size_t index) const
    {
        const auto target = RegionTarget(index);
        if (!target.valid)
        {
            return "아직 탐험한 외부 지역이 없습니다.";
        }
        return target.name + " (" + std::to_string(static_cast<long long>(target.x)) + "," +
               std::to_string(static_cast<long long>(target.y)) + ") / " +
               std::to_string(
                   static_cast<long long>(std::hypot(WorldX() - target.x, WorldY() - target.y))) +
               "타일";
    }

    QuestDestination RuinsQuestTarget(const std::string& id) const
    {
        const auto& journal = legacy.rpg.Journal();
        const auto* definition = Quests::Find(id);
        const auto next = journal.NextObjective(id);
        const bool active = journal.Phase(id) == Quests::Phase::Active;
        const auto* objective = active && definition && next < definition->objectives.size()
                                    ? &definition->objectives[next]
                                    : nullptr;
        const bool stage = legacy.journey.StageTwo();
        const auto entry = [&]() -> QuestDestination
        {
            return {true, legacy.journey.OriginX() + 8, legacy.journey.OriginY() + 11,
                    "연금원 입구 포털 / E 마을 귀환"};
        };
        if (objective && objective->hint == Quests::Hint::Ruins)
        {
            if (!stage)
            {
                return legacy.journey.Away()
                           ? QuestDestination{false, 0, 0, "R로 잿빛 마을 귀환 후 동쪽 포털 E"}
                           : QuestDestination{true, 12, 11, "광장 동쪽 연금원 포털 / E 진입"};
            }
            if (objective->kind == Quests::Goal::RuinsEntered)
            {
                return {false, 0, 0, "연금원 방문 기록 확인 중"};
            }
            unsigned index = objective->kind == Quests::Goal::RuinsAttune    ? objective->subject
                             : objective->kind == Quests::Goal::RuinsCaptain ? 2u
                             : legacy.combat.SealActive(0)                   ? 1u
                                                                             : 0u;
            const auto arena = LevelOneMap::BossArena(static_cast<int>(index));
            return {true, legacy.journey.OriginX() + arena.x, legacy.journey.OriginY() + arena.y,
                    std::string(farmingMap.ArenaName(static_cast<int>(index))) +
                        (objective->kind == Quests::Goal::RuinsAttune  ? " / E 문양 안정화"
                         : objective->kind == Quests::Goal::RuinsSeals ? " / 처치 후 E 봉인 해제"
                                                                       : " / 기사대장 격파")};
        }
        if (stage)
        {
            return entry();
        }
        if (legacy.journey.Away())
        {
            return {false, 0, 0, "R로 잿빛 마을 귀환 후 의뢰 상담·보고"};
        }
        if (objective && objective->kind == Quests::Goal::NamedTalk)
        {
            const auto* resident = legacy.society.FindResident(objective->subject);
            if (resident)
            {
                return {true, resident->position.x, resident->position.y,
                        VillageSociety::ResidentName(*resident) + " / E 연금원 복원 상담"};
            }
        }
        return {true, 10, 13, "잿빛 마을 게시판 / L 수락·보고"};
    }

    QuestDestination QuestTarget(const std::string& id) const
    {
        const auto& journal = legacy.rpg.Journal();
        if (journal.Phase(id) == Quests::Phase::Completed)
        {
            return {false, 0, 0, "의뢰 완료"};
        }
        if (Quests::RuinsQuest(id))
        {
            return RuinsQuestTarget(id);
        }
        const auto* definition = Quests::Find(id);
        const auto next = journal.NextObjective(id);
        if (definition && definition->region >= 0)
        {
            const auto& story = *WorldStories::At(definition->region);
            if (journal.Phase(id) != Quests::Phase::Active)
            {
                return {true, WorldStories::PostX(story.village), WorldStories::StreetY - 3.,
                        std::string(VillageSociety::Name(story.village)) +
                            " 우체국 / 당사자에게 수락·보고"};
            }
            if (next < definition->objectives.size())
            {
                const auto& objective = definition->objectives[next];
                if (objective.kind == Quests::Goal::NamedTalk ||
                    objective.kind == Quests::Goal::ReconcileBond)
                {
                    const auto* resident = legacy.society.FindResident(
                        objective.kind == Quests::Goal::NamedTalk ? objective.subject
                                                                  : story.giver);
                    if (resident)
                    {
                        return {true, resident->position.x, resident->position.y,
                                VillageSociety::ResidentName(*resident) +
                                    (objective.kind == Quests::Goal::ReconcileBond
                                         ? " / E 협력 중재"
                                         : " / E 대화")};
                    }
                }
                if (objective.kind == Quests::Goal::Visit)
                {
                    return {true, objective.x, objective.y, objective.text};
                }
                if (objective.hint == Quests::Hint::Hunt || objective.kind == Quests::Goal::Herb)
                {
                    if (legacy.journey.Away())
                    {
                        return {false, 0, 0, "현재 원정에서 목표 처치·재료 전리품 습득"};
                    }
                    // The north expedition's existing road reaches the southern edge at local x=40.
                    const int regionX =
                        static_cast<int>(WorldStories::CenterX(story.village)) / LevelOneMap::Size;
                    return {true, regionX * LevelOneMap::Size + 40., -81,
                            "마을 북쪽 원정 / 사냥·재료 전리품"};
                }
            }
        }
        if (definition && journal.Phase(id) == Quests::Phase::Active &&
            next < definition->objectives.size() &&
            definition->objectives[next].kind == Quests::Goal::NpcTalk)
        {
            return {false, 0, 0, "주민 근처 E로 대화"};
        }
        switch (journal.NextHint(id))
        {
        case Quests::Hint::Market:
            return {true, 30, 9, "연금술 장터"};
        case Quests::Hint::Garden:
            return {true, 31, 23, "약초 정원 / 초록 전리품"};
        case Quests::Hint::Bench:
            return {true, 23, 7, "연금술 제작대 / C"};
        case Quests::Hint::Skills:
            return {false, 0, 0, "K에서 스킬 한 종 습득"};
        case Quests::Hint::Boss:
            if (legacy.combat.bossAwakened)
            {
                for (int i = 0; i < LevelOneMap::BossArenaCount; ++i)
                {
                    if (!(journal.BossMask() & (1u << i)))
                    {
                        const auto arena = LevelOneMap::BossArena(i);
                        return {true, legacy.journey.OriginX() + arena.x,
                                legacy.journey.OriginY() + arena.y, arena.name};
                    }
                }
            }
            // Locked bosses use the existing twelve-kill unlock.
        case Quests::Hint::Hunt:
            if (legacy.journey.Away())
            {
                return {false, 0, 0, "현재 원정에서 사냥·스킬 사용"};
            }
            return {true, LevelOneMap::VillageEast + 4., LevelOneMap::EastGateY,
                    "동문 밖 사냥터 / 보스는 12마리 후 해금"};
        default:
            return {true, 10, 13,
                    id == QuestIds::Erin ? "광장 게시판 또는 에린에게 보고" : "잿빛 마을 게시판"};
        }
    }

    std::string QuestDirection(const std::string& id) const
    {
        const auto target = QuestTarget(id);
        if (!target.valid)
        {
            return target.name;
        }
        return target.name + " (" + std::to_string(static_cast<long long>(target.x)) + "," +
               std::to_string(static_cast<long long>(target.y)) + ") / " +
               std::to_string(
                   static_cast<long long>(std::hypot(WorldX() - target.x, WorldY() - target.y))) +
               "타일";
    }

    QuestDestination BossTarget(int arena) const
    {
        const auto target = BossJournal::Goal(legacy.combat, arena);
        return {target.valid, legacy.journey.OriginX() + target.x,
                legacy.journey.OriginY() + target.y, target.name};
    }

    std::string BossDirection(int arena) const
    {
        const auto target = BossTarget(arena);
        if (!target.valid)
        {
            return BossJournal::Status(legacy.combat, arena);
        }
        return target.name + " (" + std::to_string(static_cast<long long>(target.x)) + "," +
               std::to_string(static_cast<long long>(target.y)) + ") / " +
               std::to_string(
                   static_cast<long long>(std::hypot(WorldX() - target.x, WorldY() - target.y))) +
               "타일";
    }

    bool NearPortal() const
    {
        const bool stage = legacy.journey.StageTwo();
        return (stage || !legacy.journey.Away()) &&
               std::hypot(CombatX() - (stage ? 8 : 12), CombatY() - 11) < 2.2;
    }

    int NearRuinsRune() const
    {
        if (!legacy.journey.StageTwo() || !legacy.combat.bossDefeated)
        {
            return -1;
        }
        for (int i = 0; i < 3; ++i)
        {
            const auto arena = LevelOneMap::BossArena(i);
            if (std::hypot(CombatX() - arena.x, CombatY() - arena.y) < 2.5)
            {
                return i;
            }
        }
        return -1;
    }

    bool NearCamp() const
    {
        return RegionMemories::External(legacy.journey.ActiveRegion()) &&
               std::hypot(CombatX() - 40, CombatY() - 40) <= 2.6;
    }

    bool CampSafe() const
    {
        if (!NearCamp() || !legacy.CanSave() || legacy.combat.PlayerDead())
        {
            return false;
        }
        for (const auto& enemy : legacy.combat.enemies)
        {
            if (enemy.health > 0 &&
                (!enemy.boss || enemy.worldBoss || legacy.combat.bossAwakened) &&
                std::hypot(enemy.x - CombatX(), enemy.y - CombatY()) <= 6)
            {
                return false;
            }
        }
        return true;
    }

private:

    const LegacyState& legacy;
    const LevelOneMap& farmingMap;
    const double m_WorldX, m_WorldY, m_CombatX, m_CombatY;
};
