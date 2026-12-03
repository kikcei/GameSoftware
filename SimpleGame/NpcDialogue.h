#pragma once

#include "NpcRelationships.h"

// Dialogue reads the speaker's own knowledge; it never consults distant village boards.
namespace NpcDialogue
{
    inline std::string Ruins(const VillageSociety::Resident& resident, const RpgProgress& rpg)
    {
        if (resident.id != 2 && resident.id != 3)
        {
            return "";
        }
        const auto& journal = rpg.Journal();
        if (journal.Phase(QuestIds::RuinsRestoration) == Quests::Phase::Completed)
        {
            return resident.id == 2
                       ? "연금원의 세 불빛을 보았어요. 끊어진 기록을 다시 이웃의 이야기로 "
                         "만들어 주었군요. 영혼핵에 관한 예전 선택도 그대로 기억하고 있어요. "
                       : "세 문양과 귀환로를 지도에 남겼어요. 이제 연금원에 가면 당신이 켠 "
                         "불빛이 길을 알려 줄 거예요. ";
        }
        if (journal.Phase(QuestIds::RuinsSurvey) == Quests::Phase::Completed)
        {
            return resident.id == 2
                       ? "기사대장의 기록은 파괴보다 복원에 쓸 수 있어요. 제 이야기를 듣고 "
                         "로웬에게 길을 물어보세요. 새 재료를 바칠 필요는 없어요. "
                       : "동쪽 수비대장 터, 중앙 수비대장 터, 기사대장 터 순서예요. 다시 "
                         "찾아가 주변 적을 정리하고 문양 가까이에서 E로 불씨를 이어 주세요. ";
        }
        if (journal.Phase(QuestIds::RuinsSurvey) == Quests::Phase::Ready)
        {
            return "조사 기록이 모였군요. 먼저 잿빛 마을 게시판에서 L로 보고해 주세요. "
                   "그 뒤 복원 방법을 함께 이야기해요. ";
        }
        if (journal.CanAccept(QuestIds::RuinsSurvey) ||
            journal.Phase(QuestIds::RuinsSurvey) == Quests::Phase::Active)
        {
            return "광장 동쪽 포털 너머 연금원에는 아직 끊어진 기록이 있어요. 잿빛 게시판의 "
                   "연금원 조사 의뢰를 확인하세요. 전에 해제한 봉인과 기사대장 처치도 "
                   "기록으로 인정해요. ";
        }
        return "";
    }

    inline std::string Opening(const VillageSociety::Resident& resident,
                               const NpcRelationships& relations, const RpgProgress& rpg)
    {
        const int score = relations.Score(resident, rpg);
        const int belief = relations.Get(resident.id).belief;
        const std::string memory =
            Ruins(resident, rpg) + (belief == 1 ? "이웃을 위해 힘을 쓰겠다는 말은 기억하고 있어요. "
                                    : belief == 2
                                        ? "힘의 쓰임은 스스로 정한다는 말을 기억하고 있어요. "
                                        : "");
        if (score <= -5)
        {
            return memory + "당신의 선택은 기억하고 있어요. 용건만 말해 주세요.";
        }
        if (score >= 8)
        {
            return memory + "다시 만나 반가워요. 도움이 필요하면 이야기해 주세요.";
        }
        return memory + (resident.courier
                             ? "편지를 전하는 길이에요. 잠시라면 이야기할 수 있어요."
                             : "낯익은 길에서도 새 소식을 듣게 되지요. 무슨 일인가요?");
    }

    inline std::string Work(const VillageSociety::Resident& resident)
    {
        if (resident.courier)
        {
            return "편지는 직접 다른 마을까지 가져갑니다. 도착하기 전에는 그곳 사람들이 새 소식을 "
                   "알 수 없어요.";
        }
        if (resident.id == RpgProgress::GiverId)
        {
            return "주민의 치료약을 정제하고 있어요. 맡긴 영혼핵은 단 하나예요. 의뢰 확인을 "
                   "선택하면 진행 상황을 볼 수 있어요.";
        }
        const char* lines[] = {"저는 안전한 길과 이웃의 안부를 먼저 살펴요. 힘보다 함께 살아갈 수 "
                               "있는 마을이 중요해요.",
                               "물건과 일자리가 있는 곳을 찾고 있어요. 다른 마을 이야기도 직접 "
                               "전해 들은 것만 믿으려 해요.",
                               "주술과 정수의 쓰임을 연구해요. 자신에게 힘을 쓰는 선택도 어떤 "
                               "대가를 남기는지 궁금해요."};
        return lines[resident.personality];
    }

    inline std::string News(const VillageSociety::Resident& resident,
                            const NpcRelationships& relations, const RpgProgress& rpg)
    {
        if (relations.Score(resident, rpg) <= -5)
        {
            return "아직 당신에게 마을 이야기를 전할 만큼 신뢰하지는 않아요.";
        }
        int origin = -1;
        for (int i = 0; i < VillageSociety::VillageCount; ++i)
        {
            if (resident.known[i].version &&
                (origin < 0 || resident.known[i].version > resident.known[origin].version))
            {
                origin = i;
            }
        }
        if (origin < 0)
        {
            return "아직 전해 들은 소식이 없어요.";
        }
        return std::string("제가 전해 들은 ") + VillageSociety::Name(origin) + " 이야기예요. " +
               VillageSociety::Headline(resident.known[origin]);
    }

    inline std::string ChoiceMemory(const VillageSociety::Resident& resident,
                                    const NpcRelationships& relations, const RpgProgress& rpg)
    {
        int choice = relations.Get(resident.id).heardChoice;
        if (resident.id == RpgProgress::GiverId)
        {
            choice = rpg.QuestState() == RpgProgress::Quest::Helped ? 1
                     : rpg.QuestState() == RpgProgress::Quest::Kept ? 2
                                                                    : 0;
        }
        if (!choice)
        {
            return "의뢰 결과에 관해 확인된 소식을 아직 듣지 못했습니다.";
        }
        if (choice == 1)
        {
            return resident.personality == 2
                       ? "치료에 영혼핵을 썼다고 들었어요. 그 힘의 다른 쓰임도 궁금하네요."
                       : "주민의 치료를 도운 일은 기억하고 있어요. 고마워요.";
        }
        return resident.personality == 2 && resident.id != RpgProgress::GiverId
                   ? "영혼핵으로 자신의 힘을 택했다지요. 주술의 가능성을 직접 살피려는 선택으로 "
                     "보이네요."
                   : "의뢰의 영혼핵을 자신에게 쓴 선택은 쉽게 잊히지 않을 것 같아요.";
    }

    inline std::string BeliefReply(const VillageSociety::Resident& resident, int belief)
    {
        const int effect = NpcRelationships::BeliefEffect(resident.personality, belief);
        return effect > 0   ? "그 생각에는 공감해요. 오늘 한 말은 기억할게요."
               : effect < 0 ? "저는 생각이 달라요. 당신의 생각은 기억해 둘게요."
                            : "그럴 수도 있겠네요. 당신의 입장을 기억할게요.";
    }

    inline std::string Social(const VillageSociety::Resident& resident,
                              const VillageSociety& society)
    {
        std::string result;
        const auto* story = WorldStories::ForResident(resident.id);
        if (story)
        {
            const auto* bond = society.bonds.Find(story->giver, story->partner);
            result =
                std::string(bond && bond->reconciled ? story->resolution : story->dispute) + " ";
        }
        for (const auto& neighbor : society.bonds.Neighbors(resident.id))
        {
            const auto* other = society.FindResident(neighbor.first);
            const auto* bond = society.bonds.Find(resident.id, neighbor.first);
            if (other && bond)
            {
                result += VillageSociety::ResidentName(*other) + ": " +
                          NpcBonds::Label(bond->affinity) + " " + std::to_string(bond->affinity) +
                          ", 만남 " + std::to_string(bond->meetings) + "회. ";
            }
        }
        return result.empty()
                   ? "아직 깊이 알고 지내는 이웃은 없어요. 길에서 만나는 이들과 이야기를 나눠요."
                   : result + "관계와 만남은 이사하거나 다시 시작해도 기억합니다.";
    }
} // namespace NpcDialogue
