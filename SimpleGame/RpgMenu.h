#pragma once

#include "Renderer.h"
#include "RpgProgress.h"
#include "NpcDialogue.h"
#include "PlayerSkills.h"
#include "VillageEconomy.h"
#include <array>
#include <cmath>
#include <sstream>
#include <vector>

class RpgMenu
{
public:

    enum class Page
    {
        Closed,
        Journal,
        Inventory,
        Crafting,
        Shop,
        Dialogue,
        Skills
    };
    enum class Action
    {
        Accept,
        Complete,
        Tonic,
        EquipSimple,
        EquipAsh,
        EquipSpirit,
        Power,
        Vitality,
        Spirit,
        Elixir,
        AshFocus,
        CraftTonic,
        SpiritFocus,
        Trade,
        NpcGreet,
        NpcWork,
        NpcNews,
        NpcDuty,
        NpcPower,
        NpcGift,
        NpcQuest,
        LearnBolt,
        LearnWard,
        LearnReclaim,
        TrackQuest,
        NpcSocial,
        NpcRegionalQuest,
        NpcReconcile
    };

    struct Option
    {
        Action action;
        std::string label, detail;
        bool enabled, irreversible = false;
        unsigned tradeOffer = 0;
        std::string questId;
        VillageTrade::Quote tradeQuote;
    };

    struct Context
    {
        bool questContact = false, bench = false, shop = false;
        const VillageSociety::Resident* speaker = nullptr;
        const NpcRelationships* relations = nullptr;
        bool nearSpeaker = false;
        const PlayerSkills* skills = nullptr;
        bool questBoard = false;
        std::string questDestination;
        const VillageSociety* society = nullptr;
        int regionalVillage = -1;
        const VillageEconomy* economy = nullptr;
        int marketVillage = 0;

        Quests::Access QuestAccess() const
        {
            return {questBoard, questContact, regionalVillage,
                    nearSpeaker && speaker ? static_cast<int>(speaker->id) : -1};
        }
    };

    bool Open() const
    {
        return m_Page != Page::Closed;
    }

    Page Current() const
    {
        return m_Page;
    }

    std::size_t Selected(std::size_t count) const
    {
        return count ? m_Selected % count : 0;
    }

    bool Confirming() const
    {
        return m_Confirm;
    }

    void Confirm()
    {
        m_Confirm = true;
    }

    void Toggle(Page page)
    {
        m_Page = m_Page == page ? Page::Closed : page;
        m_Selected = 0;
        m_Confirm = false;
        m_Feedback.clear();
        m_QuantityIndex = 0;
        m_TradeQuotesReady = false;
    }

    bool Close()
    {
        m_TradeQuotesReady = false;
        if (!Open())
        {
            return false;
        }
        if (m_Confirm)
        {
            m_Confirm = false;
        }
        else
        {
            m_Page = Page::Closed;
        }
        return true;
    }

    void Navigate(int direction, std::size_t count)
    {
        m_TradeQuotesReady = false;
        if (count)
        {
            m_Selected = (m_Selected + count + direction) % count;
        }
        m_Confirm = false;
        m_Feedback.clear();
    }

    unsigned TradeQuantity() const
    {
        return VillageTrade::Quantities()[m_QuantityIndex];
    }

    void AdjustTradeQuantity(int direction)
    {
        if (m_Page == Page::Shop)
        {
            m_TradeQuotesReady = false;
            const auto count = VillageTrade::Quantities().size();
            m_QuantityIndex = (m_QuantityIndex + count + direction) % count;
            m_Feedback.clear();
        }
        else if (m_Page == Page::Journal)
        {
            const auto count = Quests::Catalog().size();
            m_QuestIndex = (m_QuestIndex + count + direction) % count;
            m_Selected = 0;
            m_Confirm = false;
            m_Feedback.clear();
        }
    }

    const char* SelectedQuest() const
    {
        return Quests::Catalog()[m_QuestIndex % Quests::Catalog().size()].id;
    }

    void SelectQuest(const std::string& id)
    {
        for (std::size_t i = 0; i < Quests::Catalog().size(); ++i)
        {
            if (id == Quests::Catalog()[i].id)
            {
                m_QuestIndex = i;
                m_Selected = 0;
                return;
            }
        }
    }

    void Notify(const std::string& message)
    {
        m_Feedback = message;
    }

    VillageTrade::Quote DisplayedTrade(unsigned offer, unsigned quantity, int village) const
    {
        if (m_TradeQuotesReady && offer < m_TradeQuotes.size())
        {
            const auto& quote = m_TradeQuotes[offer];
            if (quote.offer == offer && quote.quantity == quantity && quote.village == village)
            {
                return quote;
            }
        }
        VillageTrade::Quote invalid;
        invalid.village = village;
        invalid.offer = offer;
        invalid.quantity = quantity;
        return invalid;
    }

    std::vector<Option> Options(const RpgProgress& rpg, int level, const Context& context) const
    {
        using Recipe = RpgProgress::Recipe;
        const bool bench = context.bench, shop = context.shop;
        if (m_Page == Page::Skills)
        {
            if (!context.skills)
            {
                return {{Action::LearnBolt, "스킬 정보를 확인할 수 없습니다.", "Esc로 닫으세요.",
                         false}};
            }
            std::vector<Option> result;
            for (unsigned i = 0; i < 3; ++i)
            {
                const auto id = static_cast<PlayerSkills::Id>(i);
                const auto action =
                    static_cast<Action>(static_cast<unsigned>(Action::LearnBolt) + i);
                const int rank = context.skills->Rank(id);
                const std::string label = std::string(PlayerSkills::Key(id)) + " " +
                                          PlayerSkills::Name(id) + " " + std::to_string(rank) +
                                          "/3 [" + context.skills->StateLabel(id) + "] / " +
                                          (rank == 3 ? "최대"
                                           : rank    ? "강화"
                                                     : "습득");
                const int preview = (std::min)(3, rank + 1);
                std::string detail =
                    (rank == 3 ? "최대 단계 효과. " : "스킬 1점 사용. 다음 단계 효과: ") +
                    PlayerSkills::Description(id, preview);
                if (rank < 3)
                {
                    detail += " 필요 레벨 " + std::to_string(1 + rank * 5) +
                              ". 투자 초기화는 지원하지 않습니다.";
                }
                result.push_back(
                    {action, label, detail, context.skills->CanLearn(id, level), true});
            }
            return result;
        }
        if (m_Page == Page::Dialogue)
        {
            if (!context.speaker || !context.relations)
            {
                return {{Action::NpcWork, "대화 상대를 찾을 수 없습니다.",
                         "Esc로 닫고 다시 접근하세요.", false}};
            }
            const auto& resident = *context.speaker;
            const auto& relations = *context.relations;
            const auto memory = relations.Get(resident.id);
            const bool speakerInRange = context.nearSpeaker;
            const std::string prefix = speakerInRange ? "" : "상대에게 다시 접근해야 합니다. ";
            const std::string belief =
                memory.belief ? "이미 이 주민에게 입장을 밝혔습니다."
                              : "이 주민에게 한 번만 답할 수 있으며 선택은 기억됩니다. ";
            const bool gifted = (memory.flags & 2u) != 0;
            std::string gift =
                gifted ? "이미 이 주민에게 선물을 전달했습니다."
                       : std::string(resident.personality == 2 ? "정수 1개" : "약초 2개") +
                             "를 전달합니다. 관계 +4, 주민당 한 번. ";
            if (!gifted && !relations.CanGive(resident, rpg))
            {
                gift += "필요한 재료가 부족합니다.";
            }
            std::vector<Option> result{
                {Action::NpcGreet, "인사하기",
                 prefix +
                     (memory.flags & 1u ? "이미 인사한 사이입니다. 관계는 추가로 오르지 않습니다. "
                                        : "첫 인사 관계 +2. ") +
                     NpcDialogue::Opening(resident, relations, rpg) + " " +
                     NpcDialogue::ChoiceMemory(resident, relations, rpg),
                 speakerInRange},
                {Action::NpcWork, "일과 성향 묻기", prefix + NpcDialogue::Work(resident),
                 speakerInRange},
                {Action::NpcNews, "전해 들은 마을 소식 묻기",
                 prefix + NpcDialogue::News(resident, relations, rpg),
                 speakerInRange && relations.Score(resident, rpg) > -5},
                {Action::NpcDuty, "입장: 힘은 이웃을 위해 써야 한다",
                 prefix + belief + "관계 변화 " +
                     std::to_string(NpcRelationships::BeliefEffect(resident.personality, 1)),
                 speakerInRange && !memory.belief, true},
                {Action::NpcPower, "입장: 힘의 쓰임은 스스로 정한다",
                 prefix + belief + "관계 변화 " +
                     std::to_string(NpcRelationships::BeliefEffect(resident.personality, 2)),
                 speakerInRange && !memory.belief, true},
                {Action::NpcGift, "관심 있는 재료 선물하기", prefix + gift,
                 speakerInRange && relations.CanGive(resident, rpg)}};
            if (resident.id == RpgProgress::GiverId)
            {
                result.push_back({Action::NpcQuest, "에린의 치료 의뢰 확인",
                                  prefix + rpg.Objective(), speakerInRange});
            }
            if (context.society)
            {
                result.push_back({Action::NpcSocial, "이웃과의 관계 묻기",
                                  prefix + NpcDialogue::Social(resident, *context.society),
                                  speakerInRange});
                const auto* story = WorldStories::ForResident(resident.id);
                if (story)
                {
                    result.push_back(
                        {Action::NpcRegionalQuest, story->title,
                         prefix + story->description + " / " + rpg.Journal().Status(story->id),
                         speakerInRange});
                    const auto* bond = context.society->bonds.Find(story->giver, story->partner);
                    const bool canReconcile =
                        rpg.Journal().CanReconcile(story->village) && bond && !bond->reconciled;
                    result.push_back(
                        {Action::NpcReconcile, "두 사람의 협력 중재하기",
                         prefix +
                             std::string(bond && bond->reconciled
                                             ? "이미 협력을 중재했습니다. 의뢰에서 한 번만 보상을 "
                                               "보고할 수 있습니다. "
                                         : canReconcile ? "두 사람의 입장과 조사 결과를 전합니다. "
                                                          "NPC 간 관계 +12, 최소 협력 6. "
                                                        : "지역 의뢰를 수락하고 두 사람의 대화와 "
                                                          "고유 목표를 먼저 마치세요. ") +
                             (bond && bond->reconciled ? story->resolution : story->dispute),
                         speakerInRange && canReconcile, true});
                }
            }
            return result;
        }
        if (m_Page == Page::Shop)
        {
            if (!context.economy || !context.society)
            {
                return {
                    {Action::Trade, "시장 정보를 확인할 수 없습니다.", "Esc로 닫으세요.", false}};
            }
            std::vector<Option> result;
            const unsigned quantity = TradeQuantity();
            for (unsigned i = 0; i < VillageTrade::Offers().size(); ++i)
            {
                const auto& offer = VillageTrade::Offers()[i];
                const auto quote = context.economy->GetQuote(rpg, *context.society,
                                                             context.marketVillage, i, quantity);
                const std::string direction = offer.buying ? "구매" : "판매";
                const std::string label = direction + " / " + VillageTrade::Name(offer.item) + " " +
                                          std::to_string(quantity) + "개 (" +
                                          std::to_string(quote.total) + "동전) / 재고 " +
                                          std::to_string(quote.stock);
                std::string detail = "보유 " + std::to_string(rpg.ItemCount(offer.item)) + "/" +
                                     std::to_string(VillageTrade::Capacity(offer.item)) +
                                     ". 마을 창고 " + std::to_string(quote.stock) + "/" +
                                     std::to_string(quote.capacity) + ". 수량별 단가 " +
                                     std::to_string(quote.minimumPrice) + "~" +
                                     std::to_string(quote.maximumPrice) + "동전. " +
                                     VillageTrade::Message(quote.status);
                if (!shop)
                {
                    detail =
                        "장터 (30,7) 또는 마을 우체국 교역 창구 근처에서 거래하세요. " + detail;
                }
                result.push_back({Action::Trade, label, detail,
                                  shop && quote.status == VillageTrade::Status::Ready, false, i, "",
                                  quote});
            }
            return result;
        }
        if (m_Page == Page::Journal)
        {
            const std::string id = SelectedQuest();
            const auto& journal = rpg.Journal();
            const auto& definition = *Quests::Find(id);
            const auto access = context.QuestAccess();
            const bool ready = journal.Phase(id) == Quests::Phase::Ready;
            std::string detail = context.questDestination;
            if (journal.Phase(id) == Quests::Phase::Dormant && !journal.CanAccept(id))
            {
                detail = std::string("먼저 완료할 의뢰: ") +
                         Quests::Find(definition.prerequisite)->title;
            }
            if (ready && journal.CanClaim(id, access) && !rpg.CanClaimQuest(id, access))
            {
                detail = "동전 보유 한도를 넘습니다. 상점에서 공간을 확보한 뒤 보고하세요. 보상은 "
                         "남아 있습니다.";
            }
            const bool accept = journal.CanAccept(id) && Quests::Allowed(definition, access);
            return {{ready ? Action::Complete : Action::Accept,
                     ready                                         ? "보고하고 보상 받기"
                     : journal.Phase(id) == Quests::Phase::Dormant ? "의뢰 수락"
                                                                   : journal.Status(id),
                     detail, ready ? rpg.CanClaimQuest(id, access) : accept, false, 0, id},
                    {Action::TrackQuest, id == journal.Tracked() ? "현재 추적 중" : "이 의뢰 추적",
                     "HUD와 미니맵에 다음 목표를 표시합니다.", id != journal.Tracked(), false, 0,
                     id}};
        }
        if (m_Page == Page::Crafting)
        {
            std::vector<Option> result;
            const Recipe recipes[] = {Recipe::QuestElixir, Recipe::QuestFocus, Recipe::Tonic,
                                      Recipe::SpiritFocus};
            const Action actions[] = {Action::Elixir, Action::AshFocus, Action::CraftTonic,
                                      Action::SpiritFocus};
            for (unsigned i = 0; i < 4; ++i)
            {
                std::string detail = RpgProgress::RecipeCost(recipes[i]);
                if (i == 0)
                {
                    detail +=
                        " 치료약 선택 후 인장을 만들 수 없습니다. 전달 보상은 신뢰와 제작법입니다.";
                }
                else if (i == 1)
                {
                    detail +=
                        " 인장 선택 후 치료약을 만들 수 없습니다. 보고 시 신뢰가 5 감소합니다.";
                }
                if (!bench)
                {
                    detail = "연금술 장터 건물 (23,7) 또는 (30,7) 근처에서 제작할 수 있습니다. " +
                             detail;
                }
                result.push_back({actions[i], RpgProgress::RecipeName(recipes[i]), detail,
                                  bench && rpg.CanCraft(recipes[i]), i < 2});
            }
            return result;
        }
        std::vector<Option> result{
            {Action::Tonic, "회복 영약 사용 (" + std::to_string(rpg.Tonics()) + ")",
             "체력을 40 + 영성 투자 1당 3 회복합니다. 체력이 가득 차면 소모하지 않습니다.",
             rpg.Tonics() > 0}};
        for (unsigned i = 0; i < 3; ++i)
        {
            const auto focus = static_cast<FocusKind>(i);
            const Action actions[] = {Action::EquipSimple, Action::EquipAsh, Action::EquipSpirit};
            result.push_back({actions[i], std::string("장착 / ") + RpgProgress::FocusName(focus),
                              RpgProgress::FocusEffect(focus),
                              rpg.Owns(focus) && rpg.Build().focus != focus});
        }
        result.push_back({Action::Power, "위력 투자 (" + std::to_string(rpg.Build().power) + ")",
                          "능력 1점으로 기본 피해 +2. 현재 투자 선택은 되돌릴 수 없습니다.",
                          rpg.CanTrain(0, level)});
        result.push_back(
            {Action::Vitality, "보호 투자 (" + std::to_string(rpg.Build().vitality) + ")",
             "능력 1점으로 받는 피해 -1%. 최대 30점. 현재 투자 선택은 되돌릴 수 없습니다.",
             rpg.CanTrain(1, level)});
        result.push_back({Action::Spirit, "영성 투자 (" + std::to_string(rpg.Build().spirit) + ")",
                          "능력 1점으로 습득 반경 +0.08타일, 영약 회복량 +3. 현재 투자 선택은 "
                          "되돌릴 수 없습니다.",
                          rpg.CanTrain(2, level)});
        return result;
    }

    void Draw(Renderer& r, int width, int height, const RpgProgress& rpg, int level,
              const Context& context)
    {
        m_TradeQuotesReady = false;
        if (!Open())
        {
            return;
        }
        const Color ink(.90f, .90f, .80f), muted(.57f, .63f, .62f), accent(.60f, .88f, .74f);
        r.Rect(0, 0, static_cast<float>(width), static_cast<float>(height), Color(0, 0, 0, .65f));
        if (width < 480 || height < 480)
        {
            r.Text(12, 32, "RPG 메뉴 / 창을 480x480 이상으로 늘려 주세요. Esc 닫기", ink);
            return;
        }
        const float w = (std::min)(660.f, width - 24.f), h = (std::min)(650.f, height - 24.f);
        const float x = (width - w) / 2, y = (height - h) / 2;
        r.Rect(x, y, w, h, Color(.045f, .065f, .08f, .99f));
        const auto text = [&](float row, const std::string& value, Color tint)
        {
            const auto fitted = r.FitText(value, w - 32);
            r.Text(x + 16, y + row, fitted.c_str(), tint);
        };
        const std::string title =
            m_Page == Page::Dialogue
                ? (context.speaker ? VillageSociety::ResidentName(*context.speaker) + " / 대화"
                                   : "NPC 대화")
            : m_Page == Page::Journal  ? "의뢰 수첩 / L"
            : m_Page == Page::Crafting ? "연금술 제작 / C"
            : m_Page == Page::Shop     ? "마을 상점 / B"
            : m_Page == Page::Skills   ? "주술 스킬 / K"
                                       : "소지품·장비·성장 / I";
        text(26, title + " / 동전 " + std::to_string(rpg.Coins()), accent);
        if (m_Page == Page::Journal)
        {
            const auto& definition = *Quests::Find(SelectedQuest());
            text(49,
                 std::to_string(m_QuestIndex + 1) + "/" + std::to_string(Quests::Catalog().size()) +
                     " ←→ 의뢰 선택 / " + definition.title,
                 ink);
        }
        else if (m_Page == Page::Skills && context.skills)
        {
            text(49,
                 "남은 스킬 " + std::to_string(context.skills->FreePoints(level)) +
                     "점 / 1·6·11…41레벨에 1점 / 총 9점",
                 ink);
        }
        else
        {
            text(49,
                 "약초 " + std::to_string(rpg.Herbs()) + " / 정수 " +
                     std::to_string(rpg.Essence()) + " / 의뢰 영혼핵 " +
                     std::to_string(rpg.Core()) + " / 영약 " + std::to_string(rpg.Tonics()),
                 ink);
        }
        if (m_Page == Page::Journal)
        {
            text(72,
                 std::string(rpg.Journal().Status(SelectedQuest())) +
                     (rpg.Journal().Tracked() == SelectedQuest() ? " / HUD 추적 중"
                                                                 : " / 추적 변경 가능"),
                 accent);
        }
        else if (m_Page == Page::Shop)
        {
            text(72,
                 std::string(VillageSociety::Name(context.marketVillage)) + " / ←→ " +
                     std::to_string(TradeQuantity()) + "개 / " +
                     (context.shop ? "거래 가능" : "열람 중") +
                     (context.economy ? " / 생산·소비 " +
                                            std::to_string(static_cast<int>(
                                                std::ceil(context.economy->NextCycle()))) +
                                            "초 후"
                                      : ""),
                 accent);
        }
        else if (m_Page == Page::Skills && context.skills)
        {
            text(72,
                 "마력 " + std::to_string(static_cast<int>(context.skills->Mana())) +
                     "/100 / 초당 6 회복 / Z 공명탄 · X 보호막 · V 생명 환원",
                 accent);
        }
        else if (m_Page == Page::Dialogue && context.speaker && context.relations)
        {
            const int score = context.relations->Score(*context.speaker, rpg);
            text(72,
                 std::string(VillageSociety::Personality(context.speaker->personality)) +
                     " / 관계 " + std::to_string(score) + " " + NpcRelationships::Label(score) +
                     (context.nearSpeaker ? " / 대화 중" : " / 거리 초과"),
                 accent);
        }
        else
        {
            text(72,
                 std::string(RpgProgress::FocusName(rpg.Build().focus)) + " / 남은 능력 " +
                     std::to_string(rpg.FreePoints(level)) + " / 에린 의뢰평가 " +
                     std::to_string(rpg.Trust()),
                 accent);
        }
        const auto options = Options(rpg, level, context);
        if (m_Page == Page::Shop && options.size() == m_TradeQuotes.size())
        {
            for (const auto& option : options)
            {
                m_TradeQuotes[option.tradeOffer] = option.tradeQuote;
            }
            m_TradeQuotesReady = true;
        }
        const std::size_t selected = Selected(options.size());
        const float rowHeight = (std::min)(m_Page == Page::Dialogue ? 27.f : 34.f,
                                           (h - 190) / static_cast<float>(options.size()));
        for (std::size_t i = 0; i < options.size(); ++i)
        {
            text(105 + i * rowHeight, (i == selected ? "> " : "  ") + options[i].label,
                 options[i].enabled ? (i == selected ? accent : ink) : muted);
        }
        float row = 116 + options.size() * rowHeight;
        if (!m_Feedback.empty() && m_Page != Page::Dialogue)
        {
            text(row, m_Feedback, accent);
            row += 24;
        }
        const auto paragraph = [&](const std::string& value)
        {
            std::istringstream words(value);
            std::string word, line;
            const auto emit = [&]
            {
                if (row < h - 32)
                {
                    text(row, line, ink);
                    row += 19;
                }
            };
            while (words >> word)
            {
                const std::string candidate = line.empty() ? word : line + " " + word;
                if (!line.empty() && r.FitText(candidate, w - 32) != candidate)
                {
                    emit();
                    line = word;
                }
                else
                {
                    line = candidate;
                }
            }
            if (!line.empty())
            {
                emit();
            }
            row += 8;
        };
        if (m_Confirm)
        {
            paragraph("확정한 선택은 바꿀 수 없습니다. Enter를 한 번 더 눌러 "
                      "확정하세요.");
        }
        if (!m_Feedback.empty() && m_Page == Page::Dialogue)
        {
            paragraph(m_Feedback);
        }
        paragraph(options[selected].detail);
        if (m_Page == Page::Shop && context.economy)
        {
            paragraph(std::string("지역 산업: ") +
                      VillageEconomy::Industry(context.marketVillage).specialty +
                      ". 주민 소비와 30초 생산에 따라 재고·시세가 바뀝니다. 중재한 이웃의 협력은 "
                      "생산을 돕습니다.");
            const auto* market = context.economy->At(context.marketVillage);
            if (market)
            {
                paragraph("직전 생산/소비: 약초 " + std::to_string(market->produced[0]) + "/" +
                          std::to_string(market->consumed[0]) + " · 정수 " +
                          std::to_string(market->produced[1]) + "/" +
                          std::to_string(market->consumed[1]) + " · 영약 " +
                          std::to_string(market->produced[2]) + "/" +
                          std::to_string(market->consumed[2]));
            }
        }
        if (m_Page == Page::Journal)
        {
            const std::string id = SelectedQuest();
            const auto& definition = *Quests::Find(id);
            paragraph("보상: " + rpg.Journal().RewardText(id));
            if (h >= 560)
            {
                paragraph(definition.description);
            }
            for (std::size_t i = 0; i < definition.objectives.size(); ++i)
            {
                if (row < h - 32)
                {
                    text(row, rpg.Journal().ObjectiveText(id, i), ink);
                    row += 20;
                }
            }
            if (id == QuestIds::Erin)
            {
                paragraph(rpg.Objective());
            }
        }
        text(h - 12,
             m_Page == Page::Journal    ? "←→ 의뢰 / ↑↓ 항목 / Enter 실행 / Esc 닫기 / L 전환"
             : m_Page == Page::Dialogue ? "↑↓ 대화 / Enter 답변 / Esc 닫기 / L 의뢰 / I 장비"
             : m_Page == Page::Shop
                 ? "↑↓ 상품 / ←→ 수량 1·5·10 / Enter 거래 / B·Esc 닫기"
                 : "↑↓ 선택 / Enter 실행 / Esc 닫기 / I 장비 / K 스킬 / L 의뢰 / C 제작 / B 상점",
             muted);
    }

private:

    Page m_Page = Page::Closed;
    std::size_t m_Selected = 0;
    bool m_Confirm = false;
    std::size_t m_QuantityIndex = 0;
    std::size_t m_QuestIndex = 1;
    std::string m_Feedback;
    bool m_TradeQuotesReady = false;
    std::array<VillageTrade::Quote, 6> m_TradeQuotes;
};
