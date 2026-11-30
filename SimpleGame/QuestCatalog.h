#pragma once

#include <array>
#include <string>
#include <vector>

namespace QuestIds
{
    constexpr const char Erin[] = "erin.treatment";
    constexpr const char Orientation[] = "level1.orientation";
    constexpr const char Supplies[] = "level1.supplies";
    constexpr const char Training[] = "level1.training";
    constexpr const char BossReturn[] = "level1.boss_return";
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
        ChoiceMade
    };
    enum class Hint
    {
        Board,
        Market,
        Garden,
        Hunt,
        Bench,
        Skills,
        Boss
    };
    enum class Contact
    {
        Board,
        Erin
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
    };

    struct Reward
    {
        unsigned experience = 0, coins = 0;
        const char* note = "";
    };

    struct Objective
    {
        Goal kind;
        unsigned target;
        const char* text;
        Hint hint;
        double x = 0, y = 0, radius = 0;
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
    };

    // Add quests here without adding UI branches or a new save field for each quest.
    // Stable IDs/objective order/reward promises are save contracts; changes require migration.
    inline const std::vector<Definition>& Catalog()
    {
        static const std::vector<Definition> definitions{
            {QuestIds::Erin,
             "에린의 치료 의뢰",
             "단 하나의 영혼핵을 치료약 또는 자신의 인장으로 만듭니다. 선택은 바꿀 수 없습니다.",
             "",
             Contact::Erin,
             false,
             false,
             {{Goal::ChoiceMade, 1, "치료약 또는 인장 제작", Hint::Bench}},
             {{{0, 0, "치료 전달: XP80·의뢰평가+10·제작법 / 인장 보고: XP40·의뢰평가-5·인장 유지"},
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
             "의뢰 시작 후 약초와 정수를 모아 회복 영약을 직접 제작하세요. 재료를 제출할 필요는 "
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

    inline bool Allowed(Contact contact, const Access& access)
    {
        return contact == Contact::Erin ? access.erin : access.board;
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
