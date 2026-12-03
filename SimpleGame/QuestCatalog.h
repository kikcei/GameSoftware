#pragma once

#include <array>
#include <string>
#include <vector>
#include <utility>
#include "WorldStories.h"

namespace QuestIds
{
    constexpr const char Erin[] = "erin.treatment";
    constexpr const char Orientation[] = "level1.orientation";
    constexpr const char Supplies[] = "level1.supplies";
    constexpr const char Training[] = "level1.training";
    constexpr const char BossReturn[] = "level1.boss_return";
    constexpr const char RuinsSurvey[] = "stage2.sealed_archive";
    constexpr const char RuinsRestoration[] = "stage2.living_runes";
} // namespace QuestIds

namespace Quests
{
    enum class Goal
    {
        Herb,
        Essence,
        TonicMade,
        NpcTalk,
        SkillCast,
        RegularKill,
        Visit,
        KnownSkill,
        BossKinds,
        ChoiceMade,
        NamedTalk,
        ReconcileBond,
        RuinsEntered,
        RuinsSeals,
        RuinsCaptain,
        RuinsAttune
    };
    enum class Hint
    {
        Board,
        Market,
        Garden,
        Hunt,
        Bench,
        Skills,
        Boss,
        Social,
        Ruins
    };
    enum class Contact
    {
        Board,
        Erin,
        Regional
    };
    enum class Phase
    {
        Dormant,
        Active,
        Ready,
        Completed
    };

    struct Access
    {
        bool board = false, erin = false;
        int regionalVillage = -1, resident = -1;
    };

    struct Reward
    {
        unsigned experience = 0, coins = 0;
        const char* note = "";
    };

    // Derived from the existing live/preserved stage-two combat, never a second save owner.
    struct RuinsEvidence
    {
        bool visited = false;
        unsigned seals = 0;
        bool captainDefeated = false;
    };

    struct Objective
    {
        Goal kind;
        unsigned target;
        const char* text;
        Hint hint;
        double x = 0, y = 0, radius = 0;
        unsigned subject = 0;
    };

    struct Definition
    {
        const char* id;
        const char* title;
        const char* description;
        const char* prerequisite;
        Contact contact;
        bool autoStart, ordered;
        std::vector<Objective> objectives;
        std::array<Reward, 3> rewards;
        int region = -1;
    };

    // Add quests here without adding UI branches or a new save field for each quest.
    // Stable IDs/objective order/reward promises are save contracts; changes require migration.
    inline const std::vector<Definition>& Catalog()
    {
        static const std::vector<Definition> definitions = []
        {
            std::vector<Definition> result{
                {QuestIds::Erin,
                 "에린의 치료 의뢰",
                 "단 하나의 영혼핵을 치료약 또는 자신의 인장으로 만듭니다. 선택은 바꿀 수 "
                 "없습니다.",
                 "",
                 Contact::Erin,
                 false,
                 false,
                 {{Goal::ChoiceMade, 1, "치료약 또는 인장 제작", Hint::Bench}},
                 {{{0, 0,
                    "치료 전달: XP80·의뢰평가+10·제작법 / 인장 보고: XP40·의뢰평가-5·인장 유지"},
                   {80, 0, "에린 의뢰평가 +10 / 흡혼 부적 제작법"},
                   {40, 0, "에린 의뢰평가 -5 / 잿불 인장 보유"}}}},
                {QuestIds::Orientation,
                 "잿빛 마을의 첫 걸음",
                 "장터를 둘러보고 주민과 이야기를 나누세요. 완료하면 게시판에 보고합니다.",
                 "",
                 Contact::Board,
                 false,
                 false,
                 {{Goal::Visit, 1, "연금술 장터 방문", Hint::Market, 30, 9, 3.5},
                  {Goal::NpcTalk, 1, "주민과 대화", Hint::Board}},
                 {{{10, 10, ""}, {}, {}}}},
                {QuestIds::Supplies,
                 "사냥을 위한 물자",
                 "의뢰 시작 후 약초와 정수를 모아 회복 영약을 직접 제작하세요. 재료를 제출할 "
                 "필요는 "
                 "없습니다.",
                 QuestIds::Orientation,
                 Contact::Board,
                 true,
                 false,
                 {{Goal::Herb, 3, "약초 채집·습득", Hint::Garden},
                  {Goal::Essence, 1, "정수 채집·습득", Hint::Hunt},
                  {Goal::TonicMade, 1, "회복 영약 제작", Hint::Bench}},
                 {{{20, 15, ""}, {}, {}}}},
                {QuestIds::Training,
                 "주술사의 첫 교전",
                 "배운 스킬을 두 번 사용하고 일반 적을 네 마리 처치하세요. 자동 공격 처치도 "
                 "인정합니다.",
                 QuestIds::Supplies,
                 Contact::Board,
                 true,
                 false,
                 {{Goal::KnownSkill, 1, "스킬 한 종 습득", Hint::Skills},
                  {Goal::SkillCast, 2, "스킬 사용 성공", Hint::Hunt},
                  {Goal::RegularKill, 4, "일반 적 처치", Hint::Hunt}},
                 {{{40, 25, ""}, {}, {}}}},
                {QuestIds::BossReturn,
                 "숲의 세 위협과 귀환",
                 "보스 세 종류를 처치한 뒤 잿빛 마을 게시판으로 돌아오세요. 과거 보스 처치도 "
                 "인정합니다.",
                 QuestIds::Training,
                 Contact::Board,
                 true,
                 true,
                 {{Goal::BossKinds, 3, "보스 종류별 처치", Hint::Boss},
                  {Goal::Visit, 1, "처치 후 게시판 귀환", Hint::Board, 10, 13, 2.2}},
                 {{{100, 60, ""}, {}, {}}}}};
            for (const auto& story : WorldStories::Catalog())
            {
                std::vector<Objective> objectives{
                    {Goal::NamedTalk, 1, "의뢰인의 사정 듣기", Hint::Social, 0, 0, 0, story.giver},
                    {Goal::NamedTalk, 1, "상대의 입장 듣기", Hint::Social, 0, 0, 0, story.partner}};
                switch (story.village)
                {
                case 0:
                    objectives.push_back({Goal::Visit, 1, "청동 상단 운송로 확인", Hint::Social,
                                          WorldStories::PostX(1), WorldStories::StreetY - 3., 3});
                    break;
                case 1:
                    objectives.push_back(
                        {Goal::Essence, 2, "조사할 정수 새로 채집·습득", Hint::Hunt});
                    break;
                case 2:
                    objectives.push_back(
                        {Goal::KnownSkill, 1, "공명을 살필 스킬 한 종 습득", Hint::Skills});
                    break;
                case 3:
                    objectives.push_back({Goal::TonicMade, 1, "회복 영약 직접 제작", Hint::Bench});
                    break;
                case 4:
                    objectives.push_back({Goal::Herb, 3, "약초 새로 채집·습득", Hint::Garden});
                    break;
                case 5:
                    objectives.push_back(
                        {Goal::RegularKill, 4, "순찰을 위한 일반 적 처치", Hint::Hunt});
                    break;
                case 6:
                    objectives.push_back({Goal::Visit, 1, "잿빛 마을 교류망 재방문", Hint::Social,
                                          WorldStories::PostX(0), WorldStories::StreetY - 3., 3});
                    break;
                }
                objectives.push_back({Goal::ReconcileBond, 1, "당사자에게 돌아가 협력 중재",
                                      Hint::Social, 0, 0, 0, static_cast<unsigned>(story.village)});
                result.push_back({story.id,
                                  story.title,
                                  story.description,
                                  story.village == 0
                                      ? QuestIds::Orientation
                                      : WorldStories::Catalog()[story.village - 1].id,
                                  Contact::Regional,
                                  false,
                                  true,
                                  std::move(objectives),
                                  {{{40u + static_cast<unsigned>(story.village) * 10u,
                                     20u + static_cast<unsigned>(story.village) * 5u,
                                     "두 인물의 협력 관계와 중재 기억은 저장됩니다."},
                                    {},
                                    {}}},
                                  story.village});
            }
            // Append content: existing IDs, objective order and reward promises stay intact.
            result.push_back(
                {QuestIds::RuinsSurvey,
                 "봉인된 연금원: 끊어진 기록",
                 "숲의 위협을 보고한 뒤 잿빛 마을 게시판에서 수락하세요. 포털 너머 연금원에 "
                 "진입해 두 봉인을 해제하고 기사대장을 처치한 뒤 게시판으로 돌아오세요. "
                 "이전에 남긴 연금원 방문·봉인·기사대장 처치 기록도 인정합니다.",
                 QuestIds::BossReturn,
                 Contact::Board,
                 false,
                 true,
                 {{Goal::RuinsEntered, 1, "연금원 진입", Hint::Ruins},
                  {Goal::RuinsSeals, 2, "수비대장의 봉인 해제", Hint::Ruins},
                  {Goal::RuinsCaptain, 1, "기사대장 처치", Hint::Ruins},
                  {Goal::Visit, 1, "잿빛 게시판으로 기록 전달", Hint::Board, 10, 13, 2.2}},
                 {{{120, 70, "에린과 로웬의 연금원 복원 의뢰가 이어집니다."}, {}, {}}}});
            result.push_back(
                {QuestIds::RuinsRestoration,
                 "봉인된 연금원: 다시 켜는 불씨",
                 "에린과 로웬에게 차례로 조사 결과를 이야기하세요. 연금원을 재방문해 동쪽 "
                 "수비대장, 중앙 수비대장, 기사대장의 터에 남은 문양을 순서대로 E로 "
                 "안정화하고 잿빛 게시판에 보고하세요. 안정화에는 재료가 들지 않으며 "
                 "주변 6타일의 적을 먼저 정리해야 합니다.",
                 QuestIds::RuinsSurvey,
                 Contact::Board,
                 true,
                 true,
                 {{Goal::NamedTalk, 1, "에린에게 조사 결과 상담", Hint::Social, 0, 0, 0, 2},
                  {Goal::NamedTalk, 1, "로웬에게 복원 동선 상담", Hint::Social, 0, 0, 0, 3},
                  {Goal::RuinsAttune, 1, "동쪽 수비대장 터의 문양 안정화", Hint::Ruins, 0, 0, 0, 0},
                  {Goal::RuinsAttune, 1, "중앙 수비대장 터의 문양 안정화", Hint::Ruins, 0, 0, 0, 1},
                  {Goal::RuinsAttune, 1, "기사대장 터의 문양 안정화", Hint::Ruins, 0, 0, 0, 2},
                  {Goal::Visit, 1, "잿빛 게시판에 복원 보고", Hint::Board, 10, 13, 2.2}},
                 {{{80, 50, "문양의 불빛과 두 사람의 후일담이 남습니다."}, {}, {}}}});
            return result;
        }();
        return definitions;
    }

    inline const Definition* Find(const std::string& id)
    {
        for (const auto& definition : Catalog())
        {
            if (id == definition.id)
            {
                return &definition;
            }
        }
        return nullptr;
    }

    inline bool Allowed(const Definition& definition, const Access& access)
    {
        if (definition.contact == Contact::Regional)
        {
            const auto* story = WorldStories::At(definition.region);
            return story && (access.regionalVillage == story->village ||
                             access.resident == static_cast<int>(story->giver) ||
                             access.resident == static_cast<int>(story->partner));
        }
        return definition.contact == Contact::Erin ? access.erin : access.board;
    }

    inline bool RuinsQuest(const std::string& id)
    {
        return id == QuestIds::RuinsSurvey || id == QuestIds::RuinsRestoration;
    }

    inline bool HasChoice(const Definition& definition)
    {
        for (const auto& goal : definition.objectives)
        {
            if (goal.kind == Goal::ChoiceMade)
            {
                return true;
            }
        }
        return false;
    }
} // namespace Quests
