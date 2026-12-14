#pragma once

#include "Renderer.h"
#include "GameUi.h"
#include "RpgProgress.h"
#include "NpcDialogue.h"
#include "PlayerSkills.h"
#include "VillageEconomy.h"
#include "VillageSupply.h"
#include "RegionMemories.h"
#include "BossJournal.h"
#include "CampTravel.h"
#include "ExpeditionAtlas.h"
#include "CampSupply.h"
#include "SupplyGuide.h"
#include "PatrolContracts.h"
#include "ConvoyRoadEvents.h"
#include "ConvoyAmbush.h"
#include "CargoRecovery.h"
#include <algorithm>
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
        Skills,
        Exploration,
        Bosses,
        Patrol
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
        NpcReconcile,
        TrackRegion,
        ReportRegion,
        CampInteract,
        NpcRuinsQuest,
        SupplyDelivery,
        BasicDash,
        BasicSurge,
        TrackBoss,
        TravelCamp,
        TravelVillage,
        OpenAtlas,
        CampBriefing,
        CampSupplyDelivery,
        TrackCampSupply,
        TrackVillageSupply,
        TrackResident,
        OpenPatrol,
        PatrolTalk,
        PatrolAccept,
        PatrolReport,
        PatrolPartner,
        PatrolStartEscort,
        PatrolReportEscort,
        PatrolRecall,
        PatrolTrack,
        PatrolReserve,
        PatrolSupport
    };

    struct Option
    {
        Action action;
        std::string label, detail;
        bool enabled, irreversible = false;
        unsigned tradeOffer = 0;
        std::string questId;
        VillageTrade::Quote tradeQuote;
        VillageSupply::Request supply;
        int bossArena = -1;
        int residentId = -1;
        int patrolVillage = -1;
        PatrolContracts::Offer escortOffer;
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
        const RegionMemories* regions = nullptr;
        std::string regionDestination;
        RegionMemories::Key activeRegion{0, 0};
        bool campSafe = false;
        std::string playerStats;
        std::string resourceStatus;
        const LevelOneCombat* combat = nullptr;
        int trackedBoss = -1;
        std::string atmosphereAdvice;
        CampTravel::Plan campTravel, villageTravel;
        double worldX = 0, worldY = 0;
        bool stageTwo = false;
        CampSupply::Offer campSupply;
        SupplyGuide::Goal supplyGoal;
        int trackedResident = -1;
        const PatrolContracts* patrolContracts = nullptr;
        const ConvoyRoadEvents* roadEvents = nullptr;
        const ConvoyAmbush* convoyAmbush = nullptr;
        const CargoRecovery* cargoRecovery = nullptr;
        double roadElapsed = 0;
        const LivingWorld* livingWorld = nullptr;
        PatrolContracts::Location patrolLocation;
        bool nearPatrol = false, patrolSafe = false;

        Quests::Access QuestAccess() const
        {
            return {questBoard, questContact, regionalVillage,
                    nearSpeaker && speaker ? static_cast<int>(speaker->id) : -1};
        }
    };

    enum class PointerKind
    {
        None,
        Tab,
        Option,
        Atlas
    };

    enum class PointerArea
    {
        None,
        Options,
        Details,
        Context,
        Atlas
    };

    struct PointerRect
    {
        float x = 0, y = 0, width = 0, height = 0;

        bool Contains(float px, float py) const
        {
            return std::isfinite(px) && std::isfinite(py) && width > 0 && height > 0 && px >= x &&
                   py >= y && px < x + width && py < y + height;
        }
    };

    struct PointerHit
    {
        PointerKind kind = PointerKind::None;
        PointerRect bounds;
        Page page = Page::Closed;
        std::size_t index = 0;
        Action action = Action::Accept;
        unsigned tradeOffer = 0;
        int bossArena = -1;
        int residentId = -1;
        int patrolVillage = -1, escortSlot = -1;
        unsigned escortTrip = 0;
        std::string questId;
        RegionMemories::Key region{0, 0};
    };

    void InvalidatePointer()
    {
        m_PointerReady = false;
    }

    bool PointerLayoutCurrent(int width, int height) const
    {
        return Open() && m_PointerReady && m_PointerWidth == width && m_PointerHeight == height &&
               m_PointerPage == m_Page && m_PointerAtlas == AtlasOpen();
    }

    bool HitPointer(float x, float y, int width, int height, PointerHit& hit) const
    {
        if (!PointerLayoutCurrent(width, height))
        {
            return false;
        }
        if (AtlasOpen())
        {
            if (!m_PointerGrid.Pick(x, y, hit.region))
            {
                return false;
            }
            hit.kind = PointerKind::Atlas;
            return true;
        }
        for (std::size_t i = 0; i < m_PointerCount; ++i)
        {
            if (m_PointerHits[i].bounds.Contains(x, y))
            {
                hit = m_PointerHits[i];
                return true;
            }
        }
        return false;
    }

    PointerArea ScrollArea(float x, float y, int width, int height) const
    {
        if (!PointerLayoutCurrent(width, height))
        {
            return PointerArea::None;
        }
        if (AtlasOpen())
        {
            RegionMemories::Key region;
            return m_PointerGrid.Pick(x, y, region) ? PointerArea::Atlas : PointerArea::None;
        }
        if ((m_Page == Page::Shop || m_Page == Page::Journal || m_Page == Page::Exploration) &&
            m_PointerContext.Contains(x, y))
        {
            return PointerArea::Context;
        }
        return m_PointerList.Contains(x, y)      ? PointerArea::Options
               : m_PointerDetails.Contains(x, y) ? PointerArea::Details
                                                 : PointerArea::None;
    }

    bool MatchesPointerOption(const PointerHit& hit, const std::vector<Option>& options) const
    {
        if (hit.kind != PointerKind::Option || hit.index >= options.size())
        {
            return false;
        }
        const auto& option = options[hit.index];
        return hit.action == option.action && hit.questId == option.questId &&
               hit.tradeOffer == option.tradeOffer && hit.bossArena == option.bossArena &&
               hit.residentId == option.residentId && hit.patrolVillage == option.patrolVillage &&
               hit.escortSlot == option.escortOffer.slot &&
               hit.escortTrip == option.escortOffer.trip;
    }

    void PickAtlas(const RegionMemories::Key& region, const Context& context)
    {
        if (!AtlasOpen())
        {
            return;
        }
        InvalidatePointer();
        m_AtlasCursor = ExpeditionAtlas::Bound(region);
        m_Feedback.clear();
        SelectAtlasRecord(context);
    }

    void ScrollPointerDetails(int direction)
    {
        InvalidatePointer();
        m_DetailScroll = (std::max)(0, m_DetailScroll + direction * 3);
    }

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

    bool AtlasOpen() const
    {
        return m_Page == Page::Exploration && m_AtlasOpen;
    }

    void FocusAtlas(int target, const Context& context)
    {
        InvalidatePointer();
        if (!AtlasOpen() || !context.regions)
        {
            return;
        }
        m_Feedback.clear();
        if (target == 0)
        {
            m_AtlasCursor = context.stageTwo
                                ? RegionMemories::Key{0, 0}
                                : ExpeditionAtlas::RegionAt(context.worldX, context.worldY);
            if (context.stageTwo)
            {
                m_Feedback = "연금원은 별도 공간입니다. 입구 포털로 마을에 돌아오세요.";
            }
            return;
        }
        const auto* record = target == 2
                                 ? context.regions->Find(m_AtlasCursor)
                                 : context.regions->At(SelectedRegion(context.regions->Count()));
        if (!record)
        {
            m_Feedback = "방문 기록이 있는 지역에서 목적지를 확인하세요.";
            return;
        }
        m_AtlasCursor = record->region;
        if (target == 2 && record->phase == RegionMemories::Phase::Delivery)
        {
            const int village = context.regions->Destination(record->region);
            const auto post = VillageSociety::PostOffice(village);
            m_AtlasCursor = ExpeditionAtlas::RegionAt(post.x, post.y);
            m_Feedback =
                std::string("결과 전달: ") + VillageSociety::Name(village) + " 우체국 · Tab 수첩";
        }
    }

    void ToggleAtlas(const Context& context)
    {
        m_CampSupplyShown = false;
        InvalidatePointer();
        if (m_Page != Page::Exploration)
        {
            return;
        }
        m_AtlasOpen = !m_AtlasOpen;
        m_Confirm = false;
        m_Feedback.clear();
        if (m_AtlasOpen)
        {
            FocusAtlas(context.regions && context.regions->Count() ? 1 : 0, context);
        }
    }

    void MoveAtlas(int horizontal, int vertical)
    {
        InvalidatePointer();
        if (AtlasOpen())
        {
            m_AtlasCursor = ExpeditionAtlas::Bound(
                {m_AtlasCursor.first + horizontal, m_AtlasCursor.second + vertical});
            m_Feedback.clear();
        }
    }

    void SelectAtlasRecord(const Context& context)
    {
        InvalidatePointer();
        if (!AtlasOpen() || !context.regions)
        {
            return;
        }
        const auto index = context.regions->IndexOf(m_AtlasCursor);
        if (index >= context.regions->Count())
        {
            m_Feedback =
                "이 칸에는 외부 방문 기록이 없습니다. 지도 보기로 지역이 해금되지는 않습니다.";
            return;
        }
        SelectRegion(index);
        m_AtlasOpen = false;
        m_Confirm = false;
        m_Feedback = "선택한 지역의 탐험 수첩입니다. 이동은 아래에서 별도로 선택하세요.";
    }

    void Confirm()
    {
        InvalidatePointer();
        m_Confirm = true;
    }

    void Toggle(Page page)
    {
        m_EscortShown = false;
        InvalidatePointer();
        m_AtlasOpen = false;
        m_DetailScroll = 0;
        m_DetailSelection.clear();
        m_Page = m_Page == page ? Page::Closed : page;
        m_Selected = 0;
        m_Confirm = false;
        m_Feedback.clear();
        m_QuantityIndex = 0;
        m_TradeQuotesReady = false;
        m_SupplyShown = false;
        m_CampSupplyShown = false;
    }

    bool Close()
    {
        m_EscortShown = false;
        InvalidatePointer();
        if (AtlasOpen())
        {
            m_AtlasOpen = false;
            m_Confirm = false;
            m_Feedback.clear();
            return true;
        }
        m_TradeQuotesReady = false;
        m_SupplyShown = false;
        m_CampSupplyShown = false;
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
        m_EscortShown = false;
        InvalidatePointer();
        m_DetailScroll = 0;
        m_TradeQuotesReady = false;
        m_SupplyShown = false;
        m_CampSupplyShown = false;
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
        InvalidatePointer();
        m_SupplyShown = false;
        m_CampSupplyShown = false;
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
        InvalidatePointer();
        m_SupplyShown = false;
        m_CampSupplyShown = false;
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

    std::size_t SelectedRegion(std::size_t count) const
    {
        return count ? m_RegionIndex % count : 0;
    }

    void SelectRegion(std::size_t index)
    {
        m_CampSupplyShown = false;
        InvalidatePointer();
        m_RegionIndex = index;
        m_Selected = 0;
    }

    void AdjustRegion(int direction, std::size_t count)
    {
        m_CampSupplyShown = false;
        InvalidatePointer();
        if (count)
        {
            m_RegionIndex = (m_RegionIndex + count + direction) % count;
        }
        m_Selected = 0;
        m_Confirm = false;
        m_Feedback.clear();
    }

    void Notify(const std::string& message)
    {
        m_EscortShown = false;
        m_CampSupplyShown = false;
        InvalidatePointer();
        m_Feedback = message;
        m_DetailScroll = 0;
    }

    int SelectedPatrol() const
    {
        return m_PatrolVillage;
    }

    void SelectPatrol(int village)
    {
        m_PatrolVillage = (std::max)(0, (std::min)(6, village));
        m_Selected = 0;
        m_Confirm = false;
        m_EscortShown = false;
        m_DetailScroll = 0;
        m_Feedback.clear();
        InvalidatePointer();
    }

    void AdjustPatrol(int direction)
    {
        SelectPatrol((m_PatrolVillage + 7 + direction) % 7);
    }

    PatrolContracts::Offer DisplayedEscort() const
    {
        return m_EscortShown && m_Page == Page::Patrol &&
                       m_ShownEscort.village == m_PatrolVillage &&
                       m_ShownEscortSelection == m_Selected
                   ? m_ShownEscort
                   : PatrolContracts::Offer{};
    }

    VillageTrade::Quote DisplayedTrade(unsigned offer, unsigned quantity, int village) const
    {
        if (m_TradeQuotesReady && offer < m_TradeQuotes.size() && m_TradeQuoteShown[offer])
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

    VillageSupply::Request DisplayedSupply() const
    {
        return m_SupplyShown && m_Page == Page::Journal &&
                       Quests::Find(SelectedQuest())->region == m_ShownSupply.village
                   ? m_ShownSupply
                   : VillageSupply::Request{};
    }

    CampSupply::Offer DisplayedCampSupply() const
    {
        return m_CampSupplyShown && m_Page == Page::Exploration && !AtlasOpen() &&
                       m_CampSupplyRegionIndex == m_RegionIndex &&
                       m_CampSupplySelection == m_Selected
                   ? m_ShownCampSupply
                   : CampSupply::Offer{};
    }

    void AppendResidentOption(std::vector<Option>& options, unsigned id, const RpgProgress& rpg,
                              const Context& context) const
    {
        const auto* resident = context.society ? context.society->FindResident(id) : nullptr;
        if (!resident)
        {
            return;
        }
        const bool tracked = context.trackedResident == static_cast<int>(id);
        std::string detail = context.society->RoutineDescription(*resident);
        if (context.relations)
        {
            const int score = context.relations->Score(*resident, rpg);
            detail += " 현재 관계: " + std::string(NpcRelationships::Label(score)) + " " +
                      std::to_string(score) + ". ";
        }
        detail += "메뉴를 닫으면 실제 이동 위치를 안내합니다. 가까이 다가가 E로 대화하세요. "
                  "Backspace로 인물 안내를 해제합니다. 대화·중재·보고는 직접 실행합니다.";
        options.push_back({Action::TrackResident,
                           VillageSociety::ResidentName(*resident) +
                               (tracked ? " · 인물 길잡이 해제" : " · 위치 추적"),
                           detail, true});
        options.back().residentId = static_cast<int>(id);
    }

    std::vector<Option> Options(const RpgProgress& rpg, int level, const Context& context) const
    {
        using Recipe = RpgProgress::Recipe;
        const bool bench = context.bench, shop = context.shop;
        if (m_Page == Page::Patrol)
        {
            if (!context.patrolContracts || !context.livingWorld || !context.society ||
                !context.economy)
            {
                return {{Action::PatrolTalk, "순찰대 정보를 불러올 수 없습니다.", "Esc로 닫으세요.",
                         false}};
            }
            const int village = SelectedPatrol();
            const auto& service = *context.patrolContracts;
            const auto& record = service.records[village];
            const auto& hunter = context.livingWorld->hunters[village];
            const bool inTalkRange = context.nearPatrol;
            const auto offer = service.Candidate(village, *context.economy, *context.society);
            const std::string briefing =
                service.Describe(village) + "\nLv." + std::to_string(hunter.Level()) + " / " +
                hunter.WeaponName() + " +" + std::to_string(hunter.weapon) +
                "\n화물은 기존 배달부가 실제 운반합니다. 배치와 보고는 같은 순찰대 가까이에서 "
                "실행하세요." +
                (context.roadEvents ? context.roadEvents->Describe(village, context.roadElapsed)
                                    : "") +
                (context.convoyAmbush ? context.convoyAmbush->Describe(village, context.roadElapsed)
                                      : "") +
                (context.cargoRecovery ? context.cargoRecovery->Describe(village) : "");
            std::vector<Option> result{
                {Action::PatrolTalk, record.met ? "지난 순찰과 물자길 이야기" : "순찰대와 인사하기",
                 briefing, inTalkRange},
                {Action::PatrolAccept, "공동 정찰 의뢰 수락",
                 "이 순찰대와 일반 몹 3마리의 전투에 함께 참여하세요. 순찰대 12타일 안에서 "
                 "플레이어가 공격한 적만 인정합니다. 기존 의뢰/드롭 보상은 유지합니다.",
                 inTalkRange && record.hunt == PatrolContracts::Hunt::Offered},
                {Action::PatrolReport, "공동 정찰 결과 보고",
                 briefing +
                     "\n협력 이후 실제 보급 호송이 열립니다. 추가 XP·동전은 지급하지 않습니다.",
                 inTalkRange && record.hunt == PatrolContracts::Hunt::Ready},
                {Action::PatrolPartner, "이 순찰대와 다음 사냥 동행",
                 "다음 야외 정찰에서 이 마을의 순찰대가 함께합니다. 다른 순찰대의 성장/의뢰 진행은 "
                 "보존합니다.",
                 inTalkRange && record.hunt != PatrolContracts::Hunt::Offered &&
                     service.Reserved() != village && service.preferred != village},
                {Action::PatrolStartEscort, "실물 보급 화물 호위 시작",
                 offer.reason + "\n우체국 근처의 순찰대와 접수하세요. 대화/지도만 열어 두거나 거점 "
                                "이동으로 건너뛴 구간은 동행으로 계산하지 않습니다.",
                 inTalkRange && !context.patrolLocation.field &&
                     !context.patrolLocation.escorting && context.patrolSafe && offer.ready},
                {Action::PatrolReportEscort, "호송 도착 결과 보고·복귀", briefing,
                 inTalkRange && service.Reserved() == village &&
                     service.escort.duty == PatrolContracts::Duty::Report},
                {Action::PatrolRecall, "호위 복귀 요청·출발 예약 취소",
                 "순찰대는 실제 길을 따라 복귀합니다. 화물·배달부·창고 재고는 기존 운송을 계속하며 "
                 "변경하지 않습니다. 화물 수습 중이면 순찰대가 배달부에게 돌아온 뒤 요청하세요.",
                 inTalkRange && service.Reserved() == village &&
                     !(context.cargoRecovery && context.cargoRecovery->CrewForVillage(village)) &&
                     (service.escort.duty == PatrolContracts::Duty::Outbound ||
                      service.escort.duty == PatrolContracts::Duty::Waiting)},
                {Action::PatrolTrack,
                 service.tracking ? "순찰 의뢰 길잡이 해제" : "순찰 의뢰 길잡이 켜기",
                 "공동 정찰 또는 현재 호송의 순찰대를 안내합니다. 다른 의뢰/보급/토벌 추적은 "
                 "유지합니다.",
                 service.Busy() ||
                     (service.preferred >= 0 &&
                      (service.records[service.preferred].hunt == PatrolContracts::Hunt::Active ||
                       service.records[service.preferred].hunt == PatrolContracts::Hunt::Ready))},
                {Action::PatrolReserve, "다음 실제 보급 출발 호위 예약",
                 "우체국에서 다음 실제 화물의 호위를 예약합니다. 이웃 마을의 협력·재고 조건이 맞아 "
                 "물자가 출발할 때 순찰대가 실제로 합류합니다. 물자를 새로 만들거나 즉시 배송하지 "
                 "않습니다.",
                 inTalkRange && !context.patrolLocation.field &&
                     !context.patrolLocation.escorting && context.patrolSafe &&
                     record.hunt == PatrolContracts::Hunt::Trusted && !service.Busy()},
                {Action::PatrolSupport, "순찰대에 화물 수습 지원 요청",
                 "대화를 마치면 이 순찰대가 흩어진 상자로 걸어가 회수하고 배달부에게 돌아와 "
                 "인계합니다. "
                 "전투가 끝난 뒤 요청할 수 있습니다. 플레이어가 운반하는 짐은 직접 인계하세요. "
                 "수습 중인 순찰대는 배달부에게 돌아온 뒤 복귀를 요청할 수 있습니다.",
                 inTalkRange && context.cargoRecovery && context.convoyAmbush &&
                     context.cargoRecovery->CanRequestSupport(village, service, *context.economy,
                                                              *context.society,
                                                              *context.convoyAmbush)}};
            for (auto& option : result)
            {
                option.patrolVillage = village;
            }
            result[4].escortOffer = offer;
            return result;
        }
        if (m_Page == Page::Bosses)
        {
            if (!context.combat)
            {
                return {{Action::TrackBoss, "사냥터 기록을 찾을 수 없습니다.", "Esc로 닫으세요.",
                         false}};
            }
            std::vector<Option> result;
            for (int i = 0; i < LevelOneMap::BossArenaCount; ++i)
            {
                const auto& combat = *context.combat;
                result.push_back(
                    {Action::TrackBoss, BossJournal::Name(combat.StageTwo(), i),
                     BossJournal::Describe(combat, i) + (context.trackedBoss == i
                                                             ? "\n\nEnter: 현재 길잡이 해제"
                                                             : "\n\nEnter: 이 대상의 길잡이 설정"),
                     BossJournal::Goal(combat, i).valid || context.trackedBoss == i});
                result.back().bossArena = i;
            }
            if (context.combat->bossDefeated)
            {
                const int next = LevelOneMap::BossArenaCount;
                const auto target = BossJournal::Goal(*context.combat, next);
                result.push_back({Action::TrackBoss, target.name,
                                  BossJournal::Describe(*context.combat, next) +
                                      (context.trackedBoss == next ? "\n\nEnter: 길잡이 해제"
                                                                   : "\n\nEnter: 다음 거점 안내"),
                                  true});
                result.back().bossArena = next;
            }
            return result;
        }
        if (m_Page == Page::Exploration)
        {
            if (!context.regions || !context.regions->Count())
            {
                return {{Action::OpenAtlas, "원정 지도 펼치기",
                         "주변 마을과 미탐험 지역을 지도에서 살펴봅니다. Tab으로도 열 수 있습니다.",
                         true},
                        {Action::TrackRegion, "아직 외부 원정 기록이 없습니다.",
                         "마을 지대 북쪽(-81 이하) 또는 남쪽(80 이상)을 탐험하세요.", false}};
            }
            const auto index = SelectedRegion(context.regions->Count());
            const auto& record = *context.regions->At(index);
            const auto destination = context.regions->Destination(record.region);
            const auto check = context.regions->CheckInteraction(record.region, rpg);
            const bool campAction = check == RegionMemories::Result::Restored ||
                                    check == RegionMemories::Result::Helped;
            std::vector<Option> result{
                {Action::TrackRegion, "이 지역의 흔적 추적",
                 context.regionDestination + " / " + context.regions->Objective(record) + " / " +
                     context.regions->BossSummary(record),
                 index != context.regions->TrackedIndex()},
                {Action::CampInteract,
                 record.phase == RegionMemories::Phase::Unrestored ? "신호대 복구 (약초3·정수1)"
                                                                   : "방문객의 후속 요청 돕기",
                 context.regions->Objective(record) +
                     " / 해당 신호대 2.6타일 이내, 주변 적 6타일 밖에서 확정할 수 있습니다.",
                 context.campSafe && record.region == context.activeRegion && campAction, true},
                {Action::ReportRegion, "마을에 결과 전달하고 보상 받기",
                 std::string(VillageSociety::Name(destination)) + " 우체국/게시판 / 경험치 " +
                     std::to_string(context.regions->Experience(record.region)) + " / 동전 " +
                     std::to_string(context.regions->Coins(record.region)) +
                     (record.phase == RegionMemories::Phase::Delivery &&
                              !rpg.CanGrantCoins(context.regions->Coins(record.region))
                          ? " / 지갑 한도: 동전을 먼저 사용하세요."
                          : " / 지역당 한 번"),
                 context.regions->CanReport(index, context.regionalVillage, rpg)},
                {Action::TravelCamp, "정착한 야영지로 이동",
                 context.campTravel.name + " / " + context.campTravel.reason +
                     " / 안전한 신호대 또는 인근 길에 도착합니다.",
                 context.campTravel.ready, true},
                {Action::TravelVillage, "연결 마을로 이동",
                 context.villageTravel.name + " / " + context.villageTravel.reason,
                 context.villageTravel.ready, true},
                {Action::OpenAtlas, "원정 지도 펼치기",
                 "방문·정착·처치 기록과 현재 위치를 확인합니다. 화살표 탐색 / Enter 기록 열기 "
                 "/ Tab 수첩",
                 true}};
            result.push_back(
                {Action::CampBriefing, "방문객과 보급 근황 나누기",
                 CampSupply::Briefing(context.campSupply) +
                     (context.campSupply.settled ? "\n" + context.campSupply.access : ""),
                 context.campSupply.counter});
            result.push_back({Action::CampSupplyDelivery, "연결 마을 보급품 납품",
                              context.economy && context.society
                                  ? CampSupply::Describe(context.campSupply, *context.economy, rpg,
                                                         *context.society)
                                  : "마을 창고 정보를 확인할 수 없습니다.",
                              context.campSupply.Ready()});
            result.back().supply = context.campSupply.request;
            const bool guiding =
                context.supplyGoal.Matches(true, context.campSupply.request.village, record.region);
            result.push_back(
                {Action::TrackCampSupply, guiding ? "보급 길잡이 해제" : "부족 물자 확보 경로 추적",
                 "현재 보급 요청에 맞춰 약초·정수 채집, 영약 제작과 이 신호대로의 복귀를 "
                 "안내합니다. "
                 "수요는 창고·배송에 따라 갱신됩니다. 자동 채집/거래는 없으며 U로 해제합니다.",
                 guiding || (context.campSupply.settled && context.campSupply.request.unlocked)});
            return result;
        }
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
            for (unsigned i = 3; i < static_cast<unsigned>(PlayerSkills::Id::Count); ++i)
            {
                const auto id = static_cast<PlayerSkills::Id>(i);
                result.push_back(
                    {id == PlayerSkills::Id::Dash ? Action::BasicDash : Action::BasicSurge,
                     std::string(PlayerSkills::Key(id)) + " " + PlayerSkills::Name(id) +
                         " / 기본 전투술",
                     PlayerSkills::Description(id, 1) + " 메뉴를 닫고 표시된 키로 사용하세요.",
                     true});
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
                {Action::NpcWork, "일과 성향 묻기",
                 prefix + NpcDialogue::Work(resident) +
                     (resident.courier && context.economy
                          ? " " + context.economy->CargoDescription(resident.id)
                          : "") +
                     " " + context.atmosphereAdvice +
                     (context.society ? " " + context.society->RoutineDescription(resident) : ""),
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
            if ((resident.id == 2 || resident.id == 3) &&
                !NpcDialogue::Ruins(resident, rpg).empty() &&
                rpg.Journal().Phase(QuestIds::RuinsRestoration) != Quests::Phase::Completed)
            {
                result.push_back({Action::NpcRuinsQuest, "연금원의 기록과 복원 상담",
                                  prefix + NpcDialogue::Ruins(resident, rpg), speakerInRange});
            }
            if (context.society)
            {
                result.push_back({Action::NpcSocial, "이웃과의 관계 묻기",
                                  prefix + NpcDialogue::Social(resident, *context.society),
                                  speakerInRange});
                const auto* story = WorldStories::ForResident(resident.id);
                if (story)
                {
                    const bool completed =
                        rpg.Journal().Phase(story->id) == Quests::Phase::Completed;
                    const std::string supply =
                        completed && context.economy
                            ? VillageSupply::Describe(VillageSupply::Current(*context.economy, rpg,
                                                                             *context.society,
                                                                             story->village),
                                                      *context.economy, rpg, *context.society)
                            : "";
                    result.push_back(
                        {Action::NpcRegionalQuest,
                         completed ? "협력 마을의 보급 요청 확인" : story->title,
                         prefix + (completed ? supply
                                             : std::string(story->description) + " / " +
                                                   rpg.Journal().Status(story->id)),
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
            AppendResidentOption(result, resident.id, rpg, context);
            if (const auto* story = WorldStories::ForResident(resident.id))
            {
                AppendResidentOption(result,
                                     resident.id == story->giver ? story->partner : story->giver,
                                     rpg, context);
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
            std::vector<Option> result{
                {ready ? Action::Complete : Action::Accept,
                 ready                                         ? "보고하고 보상 받기"
                 : journal.Phase(id) == Quests::Phase::Dormant ? "의뢰 수락"
                                                               : journal.Status(id),
                 detail, ready ? rpg.CanClaimQuest(id, access) : accept, false, 0, id},
                {Action::TrackQuest, id == journal.Tracked() ? "현재 추적 중" : "이 의뢰 추적",
                 "HUD와 미니맵에 다음 목표를 표시합니다.", id != journal.Tracked(), false, 0, id}};
            if (definition.region >= 0 && context.economy && context.society &&
                journal.Phase(id) == Quests::Phase::Completed)
            {
                const auto request = VillageSupply::Current(*context.economy, rpg, *context.society,
                                                            definition.region);
                result.insert(
                    result.begin(),
                    {Action::SupplyDelivery,
                     request.Available()
                         ? std::string("보급 / ") +
                               VillageTrade::Name(static_cast<VillageTrade::Item>(request.item))
                         : "마을 보급 현황",
                     VillageSupply::Describe(request, *context.economy, rpg, *context.society),
                     request.Available() && shop && context.marketVillage == definition.region &&
                         request.quote.status == VillageTrade::Status::Ready});
                result.front().supply = request;
                const bool guiding = context.supplyGoal.Matches(false, definition.region);
                result.push_back(
                    {Action::TrackVillageSupply,
                     guiding ? "보급 길잡이 해제" : "부족 물자 확보 경로 추적",
                     "현재 요청의 재료·제작과 이 마을 우체국으로의 복귀를 안내합니다. "
                     "수요는 계속 갱신되며 실제 납품은 직접 실행합니다. U로 해제합니다.",
                     guiding || request.unlocked});
                result.back().supply = request;
            }
            const auto* story = WorldStories::At(definition.region);
            if (story)
            {
                AppendResidentOption(result, story->giver, rpg, context);
                AppendResidentOption(result, story->partner, rpg, context);
            }
            else
            {
                std::vector<unsigned> contacts;
                if (definition.contact == Quests::Contact::Erin)
                {
                    contacts.push_back(RpgProgress::GiverId);
                }
                for (const auto& objective : definition.objectives)
                {
                    if (objective.kind == Quests::Goal::NamedTalk &&
                        std::find(contacts.begin(), contacts.end(), objective.subject) ==
                            contacts.end())
                    {
                        contacts.push_back(objective.subject);
                    }
                }
                for (const auto id : contacts)
                {
                    AppendResidentOption(result, id, rpg, context);
                }
            }
            result.push_back(
                {Action::OpenPatrol, "순찰대 협력 의뢰 살펴보기",
                 "정찰 동행에서 실제 보급 화물의 호송으로 이어집니다. T에서도 열 수 있습니다.",
                 true});
            result.back().patrolVillage =
                definition.region >= 0 ? definition.region : context.marketVillage;
            return result;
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
             "체력을 40 + 영성 투자 1당 3 회복합니다. 체력이 가득 차면 소모하지 않습니다. "
             "메뉴 밖에서는 4로 빠르게 사용합니다.",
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

    void ScrollDetails(int direction)
    {
        InvalidatePointer();
        if (AtlasOpen())
        {
            m_AtlasZoom = (std::max)(0, (std::min)(2, m_AtlasZoom - direction));
            return;
        }
        m_DetailScroll = (std::max)(0, m_DetailScroll + direction * m_DetailPageLines);
    }

    static GameUi::Glyph ActionIcon(Action action)
    {
        using G = GameUi::Glyph;
        switch (action)
        {
        case Action::Tonic:
        case Action::Elixir:
        case Action::CraftTonic:
            return G::Flask;
        case Action::PatrolTalk:
            return G::Talk;
        case Action::PatrolAccept:
        case Action::PatrolPartner:
        case Action::PatrolStartEscort:
        case Action::PatrolReserve:
        case Action::PatrolRecall:
        case Action::PatrolSupport:
            return G::Shield;
        case Action::PatrolReport:
        case Action::PatrolReportEscort:
            return G::Check;
        case Action::LearnBolt:
        case Action::BasicSurge:
        case Action::Power:
            return G::Bolt;
        case Action::LearnWard:
        case Action::Vitality:
            return G::Shield;
        case Action::LearnReclaim:
        case Action::Spirit:
            return G::Reclaim;
        case Action::EquipSimple:
            return G::Blade;
        case Action::EquipAsh:
        case Action::EquipSpirit:
        case Action::AshFocus:
        case Action::SpiritFocus:
            return G::Crystal;
        case Action::TrackQuest:
        case Action::TrackBoss:
        case Action::BasicDash:
        case Action::TrackRegion:
        case Action::TrackCampSupply:
        case Action::TrackVillageSupply:
        case Action::TrackResident:
        case Action::OpenPatrol:
        case Action::PatrolTrack:
        case Action::TravelCamp:
        case Action::TravelVillage:
        case Action::OpenAtlas:
            return G::Compass;
        case Action::ReportRegion:
        case Action::Complete:
            return G::Check;
        case Action::CampInteract:
            return G::Home;
        case Action::Trade:
        case Action::SupplyDelivery:
        case Action::CampSupplyDelivery:
            return G::Coin;
        case Action::Accept:
        case Action::NpcQuest:
        case Action::NpcRegionalQuest:
        case Action::NpcRuinsQuest:
            return G::Book;
        default:
            return G::Talk;
        }
    }

    static std::string ShortLabel(const Option& option)
    {
        switch (option.action)
        {
        case Action::Tonic:
            return "회복 영약";
        case Action::Power:
            return "위력 투자";
        case Action::Vitality:
            return "보호 투자";
        case Action::Spirit:
            return "영성 투자";
        case Action::LearnBolt:
            return "공명탄";
        case Action::LearnWard:
            return "연금 보호막";
        case Action::LearnReclaim:
            return "생명 환원";
        case Action::Trade:
        {
            const auto* offer = VillageTrade::Find(option.tradeOffer);
            return offer ? std::string(offer->buying ? "구매  " : "판매  ") +
                               VillageTrade::Name(offer->item)
                         : option.label;
        }
        default:
            return option.label;
        }
    }

    void Draw(Renderer& r, int width, int height, const RpgProgress& rpg, int level,
              const Context& context)
    {
        m_EscortShown = false;
        using namespace GameUi;
        InvalidatePointer();
        m_PointerCount = 0;
        m_PointerWidth = width;
        m_PointerHeight = height;
        m_PointerPage = m_Page;
        m_PointerAtlas = AtlasOpen();
        m_TradeQuotesReady = false;
        m_SupplyShown = false;
        m_CampSupplyShown = false;
        m_TradeQuoteShown.fill(false);
        if (!Open())
        {
            return;
        }
        r.Rect(0, 0, static_cast<float>(width), static_cast<float>(height),
               Color(.025f, .02f, .04f, .83f));
        if (width < 480 || height < 480)
        {
            Text(r, 16, 32, "창을 480 × 480 이상으로 늘려 주세요. Esc 닫기", Paper(), width - 32.f);
            return;
        }
        if (AtlasOpen() && context.regions)
        {
            m_PointerGrid = ExpeditionAtlas::Draw(r, width, height, *context.regions, m_AtlasCursor,
                                                  m_AtlasZoom, context.worldX, context.worldY,
                                                  context.stageTwo, m_Feedback);
            m_PointerReady = true;
            return;
        }
        const float w = (std::min)(1040.f, width - 32.f), h = (std::min)(760.f, height - 32.f);
        const float x = (width - w) / 2, y = (height - h) / 2;
        const bool wide = w >= 800;
        const Color accent = m_Page == Page::Skills ? Violet()
                             : m_Page == Page::Shop ? Gold()
                                                    : Sage();
        Panel(r, x, y, w, h, accent);
        const Page pages[] = {Page::Inventory, Page::Skills, Page::Journal, Page::Exploration,
                              Page::Crafting,  Page::Shop,   Page::Bosses,  Page::Patrol};
        const char* tabs[] = {"I 소지품", "K 주술", "L 의뢰", "O 탐험",
                              "C 연금",   "B 교역", "P 토벌", "T 순찰"};
        const float tabW = (w - 32) / 8;
        for (int i = 0; i < 8; ++i)
        {
            const float tx = x + 16 + i * tabW;
            if (m_PointerCount < m_PointerHits.size())
            {
                auto& hit = m_PointerHits[m_PointerCount++];
                hit.kind = PointerKind::Tab;
                hit.bounds = {tx, y + 12, tabW - 4, 30};
                hit.page = pages[i];
            }
            if (m_Page == pages[i])
            {
                r.Rect(tx, y + 12, tabW - 4, 30, Color(.23f, .20f, .23f));
                r.Rect(tx, y + 40, tabW - 4, 2, accent);
            }
            Text(r, tx + 6, y + 32, tabs[i], m_Page == pages[i] ? Paper() : Muted(), tabW - 10,
                 wide ? 1.f : .8f);
        }
        std::string title =
            m_Page == Page::Dialogue
                ? (context.speaker ? VillageSociety::ResidentName(*context.speaker) : "낯선 주민")
            : m_Page == Page::Journal     ? "남겨진 부탁"
            : m_Page == Page::Crafting    ? "연금술 작업대"
            : m_Page == Page::Shop        ? "길 위의 교역소"
            : m_Page == Page::Skills      ? "공명의 주술"
            : m_Page == Page::Exploration ? "세계에 남긴 흔적"
            : m_Page == Page::Bosses      ? "수호자의 기록"
            : m_Page == Page::Patrol      ? PatrolContracts::Name(SelectedPatrol())
                                          : "여행자의 소지품";
        Text(r, x + 22, y + 78, title, Paper(), w - 190, 1.25f);
        Chip(r, Glyph::Coin, x + w - 156, y + 53, 140, std::to_string(rpg.Coins()));
        r.Line({x + 20, y + 92}, {x + w - 20, y + 92}, 1, Gold());
        const Glyph resources[] = {Glyph::Herb, Glyph::Crystal, Glyph::Flask, Glyph::Star};
        const std::string counts[] = {std::to_string(rpg.Herbs()), std::to_string(rpg.Essence()),
                                      std::to_string(rpg.Tonics()), std::to_string(rpg.Core())};
        const char* names[] = {"약초 ", "정수 ", "영약 ", "영혼핵 "};
        for (int i = 0; i < 4; ++i)
        {
            Chip(r, resources[i], x + 20 + i * (w - 40) / 4, y + 100, (w - 40) / 4,
                 (wide ? std::string(names[i]) : std::string()) + counts[i],
                 i == 0   ? Sage()
                 : i == 1 ? Violet()
                          : Gold());
        }
        std::string contextLine;
        if (m_Page == Page::Patrol && context.patrolContracts)
        {
            contextLine =
                std::string(VillageSociety::Name(SelectedPatrol())) +
                " / ← → 순찰대 선택 / 공동 정찰 " +
                std::to_string(context.patrolContracts->records[SelectedPatrol()].marks) + "/3" +
                (context.nearPatrol ? " / 대화 가능" : " / 원격 열람 · 가까이 다가가세요");
        }
        else if (m_Page == Page::Bosses && context.combat)
        {
            contextLine = "현재 사냥터 토벌 " + std::to_string(context.combat->BossesDefeated()) +
                          " / 3  ·  Enter 길잡이 설정/해제";
        }
        else if (m_Page == Page::Journal)
        {
            contextLine = std::string("← →  ") + Quests::Find(SelectedQuest())->title + "  /  " +
                          rpg.Journal().Status(SelectedQuest());
        }
        else if (m_Page == Page::Exploration && context.regions)
        {
            const auto* record = context.regions->At(SelectedRegion(context.regions->Count()));
            contextLine = record
                              ? std::string("← →  ") + context.regions->EventName(record->region) +
                                    "  /  " +
                                    std::to_string(SelectedRegion(context.regions->Count()) + 1) +
                                    "/" + std::to_string(context.regions->Count()) + "  /  방문 " +
                                    std::to_string(record->visits)
                              : "먼 길을 걸으면 새로운 흔적이 남습니다.";
        }
        else if (m_Page == Page::Shop)
        {
            contextLine = std::string(VillageSociety::Name(context.marketVillage)) +
                          "  /  ← →  수량 " + std::to_string(TradeQuantity()) +
                          (context.shop ? "  /  거래 가능" : "  /  창구에 접근하세요");
        }
        else if (m_Page == Page::Dialogue && context.speaker && context.relations)
        {
            const int score = context.relations->Score(*context.speaker, rpg);
            contextLine = std::string(VillageSociety::Personality(context.speaker->personality)) +
                          "  /  " + NpcRelationships::Label(score) + " " + std::to_string(score) +
                          (context.nearSpeaker ? "" : "  /  거리 초과");
        }
        else if (m_Page == Page::Skills && context.skills)
        {
            contextLine = "남은 주술 " + std::to_string(context.skills->FreePoints(level)) +
                          "점  /  1·6·11…41레벨에 1점";
        }
        else
        {
            contextLine = std::string(RpgProgress::FocusName(rpg.Build().focus)) + "  /  능력 " +
                          std::to_string(rpg.FreePoints(level)) + "점  /  의뢰평가 " +
                          std::to_string(rpg.Trust());
        }
        Text(r, x + 22, y + 151, contextLine, accent, w - 44);
        m_PointerContext = {x + 22, y + 130, w - 44, 26};
        const auto options = Options(rpg, level, context);
        if (options.empty())
        {
            return;
        }
        const auto selected = Selected(options.size());
        const auto& option = options[selected];
        if (m_Page == Page::Patrol && option.action == Action::PatrolStartEscort)
        {
            m_ShownEscort = option.escortOffer;
            m_ShownEscortSelection = m_Selected;
            m_EscortShown = true;
        }
        const float bodyY = y + 166, bottom = y + h - 64;
        const float listW = wide ? 310.f : w - 40;
        const float listH = wide ? bottom - bodyY : (std::max)(84.f, (bottom - bodyY) * .42f);
        m_PointerList = {x + 20, bodyY, listW, listH};
        const float rowH = wide ? 55.f : 28.f;
        const std::size_t visible =
            (std::max)(std::size_t(1), static_cast<std::size_t>((listH - 18) / rowH));
        const std::size_t first = selected < visible ? 0 : selected - visible + 1;
        for (std::size_t i = first; i < options.size() && i < first + visible; ++i)
        {
            const auto& item = options[i];
            const float rowY = bodyY + (i - first) * rowH;
            if (m_PointerCount < m_PointerHits.size())
            {
                auto& hit = m_PointerHits[m_PointerCount++];
                hit.kind = PointerKind::Option;
                hit.bounds = {x + 20, rowY, listW, rowH - 3};
                hit.index = i;
                hit.action = item.action;
                hit.questId = item.questId;
                hit.tradeOffer = item.tradeOffer;
                hit.bossArena = item.bossArena;
                hit.residentId = item.residentId;
                hit.patrolVillage = item.patrolVillage;
                hit.escortSlot = item.escortOffer.slot;
                hit.escortTrip = item.escortOffer.trip;
            }
            if (i == selected)
            {
                r.Rect(x + 20, rowY, listW, rowH - 3, Color(.22f, .20f, .24f));
                r.Rect(x + 20, rowY, 3, rowH - 3, accent);
                Diamond(r, x + 14, rowY + (rowH - 3) / 2, 3, accent);
            }
            const Color tint = item.enabled ? (i == selected ? Paper() : Gold()) : Muted();
            Glyph glyph = ActionIcon(item.action);
            if (m_Page == Page::Bosses)
            {
                glyph = item.bossArena == 0   ? Glyph::Blade
                        : item.bossArena == 1 ? Glyph::Crystal
                        : item.bossArena == 2 ? Glyph::Shield
                                              : Glyph::Compass;
            }
            if (item.action == Action::Trade)
            {
                const auto* offer = VillageTrade::Find(item.tradeOffer);
                if (offer)
                {
                    glyph = offer->item == VillageTrade::Item::Herb      ? Glyph::Herb
                            : offer->item == VillageTrade::Item::Essence ? Glyph::Crystal
                                                                         : Glyph::Flask;
                }
                // Only the selected product's total is guaranteed visible in compact layouts.
                if (i == selected && options.size() == m_TradeQuotes.size() &&
                    item.tradeOffer < m_TradeQuotes.size())
                {
                    m_TradeQuotes[item.tradeOffer] = item.tradeQuote;
                    m_TradeQuoteShown[item.tradeOffer] = true;
                    m_TradeQuotesReady = true;
                }
            }
            Icon(r, glyph, x + 39, rowY + (wide ? 24 : 13), wide ? 14.f : 9.f, tint);
            Text(r, x + 63, rowY + (wide ? 24 : 19), ShortLabel(item), tint, listW - 105);
            if (!item.enabled)
            {
                const bool complete = m_Page == Page::Bosses && context.combat &&
                                      BossJournal::Valid(item.bossArena) &&
                                      context.combat->BossArenaDefeated(item.bossArena);
                Icon(r, complete ? Glyph::Check : Glyph::Lock, x + listW + 4,
                     rowY + (wide ? 25 : 13), 8, complete ? Sage() : Muted());
            }
            if (wide)
            {
                std::string state = item.enabled ? "선택 가능" : "조건 확인";
                if (m_Page == Page::Bosses && context.combat)
                {
                    state = context.trackedBoss == item.bossArena
                                ? "길잡이 켜짐"
                                : BossJournal::Status(*context.combat, item.bossArena);
                }
                if (item.action == Action::Trade)
                {
                    state = std::to_string(item.tradeQuote.total) + " 동전 / " +
                            std::to_string(TradeQuantity()) + "개";
                }
                Text(r, x + 63, rowY + 44, state, item.enabled ? accent : Muted(), listW - 75,
                     .85f);
            }
        }
        Text(r, x + 24, bodyY + listH - 2,
             "↑ ↓  " + std::to_string(selected + 1) + " / " + std::to_string(options.size()),
             Muted(), listW, .8f);
        const float dx = wide ? x + 354 : x + 22;
        const float dy = wide ? bodyY : bodyY + listH + 8;
        const float dw = wide ? w - 376 : w - 44;
        m_PointerDetails = {dx, dy, dw, bottom - dy};
        const bool campSupply = option.action == Action::CampSupplyDelivery;
        const bool supply = option.action == Action::SupplyDelivery || campSupply;
        const bool bossPage = m_Page == Page::Bosses && context.combat;
        const float heroH = wide                                           ? 114.f
                            : (m_Page == Page::Shop || supply || bossPage) ? 58.f
                                                                           : 42.f;
        if (wide)
        {
            r.Line({dx - 16, dy}, {dx - 16, bottom}, 1, Gold());
        }
        Glyph hero = ActionIcon(option.action);
        if (m_Page == Page::Dialogue)
        {
            hero = Glyph::Talk;
        }
        if (m_Page == Page::Shop)
        {
            const auto* offer = VillageTrade::Find(option.tradeOffer);
            if (offer)
            {
                hero = offer->item == VillageTrade::Item::Herb      ? Glyph::Herb
                       : offer->item == VillageTrade::Item::Essence ? Glyph::Crystal
                                                                    : Glyph::Flask;
            }
        }
        if (supply && option.supply.Available())
        {
            hero = option.supply.item == 0   ? Glyph::Herb
                   : option.supply.item == 1 ? Glyph::Crystal
                                             : Glyph::Flask;
        }
        const float radius = wide ? 34.f : 15.f;
        Ring(r, dx + radius + 2, dy + radius + 4, radius, accent, 12);
        if (m_Page == Page::Dialogue)
        {
            const float cx = dx + radius + 2, cy = dy + radius + 4;
            r.Ellipse(cx, cy - radius * .25f, radius * .24f, radius * .3f, Paper());
            r.Triangle({cx - radius * .6f, cy + radius * .6f}, {cx, cy},
                       {cx + radius * .6f, cy + radius * .6f}, accent);
        }
        else if (m_Page == Page::Bosses && context.combat && BossJournal::Valid(option.bossArena))
        {
            BossSigil(r, dx + radius + 2, dy + radius + 4, radius * .8f,
                      context.combat->StageTwo() && option.bossArena == 2 ? 3 : option.bossArena,
                      accent);
        }
        else
        {
            Icon(r, hero, dx + radius + 2, dy + radius + 4, radius * .68f, accent);
        }
        const float infoX = dx + radius * 2 + 18;
        Text(r, infoX, dy + 24, ShortLabel(option), Paper(), dw - (infoX - dx), wide ? 1.15f : 1.f);
        if (supply)
        {
            const auto& request = option.supply;
            Text(r, infoX, dy + (wide ? 74.f : 47.f),
                 request.Available() ? std::to_string(request.quantity) + "개 / 정산 +" +
                                           std::to_string(request.quote.total) + "동전"
                 : request.unlocked ? "현재 보급 충족"
                                    : "보급 창구 해금 전",
                 Gold(), dw - (infoX - dx));
            if (request.Available())
            {
                if (campSupply)
                {
                    m_ShownCampSupply = context.campSupply;
                    m_CampSupplyShown = true;
                    m_CampSupplyRegionIndex = m_RegionIndex;
                    m_CampSupplySelection = m_Selected;
                }
                else
                {
                    m_ShownSupply = request;
                    m_SupplyShown = true;
                }
                if (wide)
                {
                    Bar(r, dx + 4, dy + 88, dw - 8, 5,
                        static_cast<float>(request.target - request.need) / request.target, Sage());
                    Text(r, dx, dy + 108,
                         "미충족 " + std::to_string(request.need) +
                             (campSupply ? "개 / O 야영지 보급" : "개 / L 보급"),
                         Muted(), dw);
                }
            }
        }
        if (!wide && bossPage)
        {
            Text(r, infoX, dy + 47, BossJournal::Status(*context.combat, option.bossArena), Sage(),
                 dw - (infoX - dx), .8f);
        }
        if (!wide && m_Page == Page::Shop)
        {
            Text(r, infoX, dy + 47,
                 std::to_string(TradeQuantity()) + "개  /  총 " +
                     std::to_string(option.tradeQuote.total) + " 동전",
                 Gold(), dw - (infoX - dx));
        }
        if (wide)
        {
            Text(r, infoX, dy + 50,
                 option.enabled ? "조건 충족 · Enter 실행" : "조건 미충족 · 아래 설명 확인",
                 option.enabled ? Sage() : Muted(), dw - (infoX - dx));
            if (m_Page == Page::Bosses && context.combat)
            {
                const auto& combat = *context.combat;
                const auto* boss = BossJournal::Find(combat, option.bossArena);
                const bool completed = BossJournal::Valid(option.bossArena) &&
                                       combat.BossArenaDefeated(option.bossArena);
                Text(r, infoX, dy + 74,
                     option.bossArena == LevelOneMap::BossArenaCount ? "토벌 완료 · 다음 여정"
                     : completed                                     ? "토벌 기록 보존됨"
                                                                     : "체력 50%에서 패턴 전환",
                     Sage(), dw - (infoX - dx), .85f);
                Bar(r, dx + 4, dy + 88, dw - 8, 5,
                    option.bossArena == LevelOneMap::BossArenaCount ? 1
                    : completed                                     ? 0
                    : boss                                          ? boss->health / boss->maxHealth
                                                                    : 1,
                    Gold());
                Text(r, dx, dy + 108,
                     "현재 지역 " + std::to_string(combat.BossesDefeated()) +
                         "/3  ·  기존 처치 기록",
                     Muted(), dw, .85f);
            }
            else if (m_Page == Page::Skills && context.skills)
            {
                const auto id = static_cast<PlayerSkills::Id>(selected);
                Pips(r, infoX + 4, dy + 71, context.skills->Rank(id),
                     PlayerSkills::Basic(id) ? 1 : 3, Violet());
                Text(r, dx, dy + 101,
                     "마력 " + std::to_string(static_cast<int>(PlayerSkills::Cost(id))) +
                         "  /  대기 " +
                         std::to_string(static_cast<int>(PlayerSkills::Cooldown(id))) + "초",
                     Muted(), dw);
            }
            else if (m_Page == Page::Shop)
            {
                Text(r, infoX, dy + 74, std::to_string(option.tradeQuote.total) + " 동전", Gold(),
                     dw - (infoX - dx));
                Bar(r, dx + 4, dy + 88, dw - 8, 5,
                    option.tradeQuote.capacity
                        ? static_cast<float>(option.tradeQuote.stock) / option.tradeQuote.capacity
                        : 0,
                    Sage());
                Text(r, dx, dy + 108,
                     "창고 " + std::to_string(option.tradeQuote.stock) + " / " +
                         std::to_string(option.tradeQuote.capacity),
                     Muted(), dw);
            }
            else if (m_Page == Page::Exploration && context.regions && !supply)
            {
                const auto* record = context.regions->At(SelectedRegion(context.regions->Count()));
                if (record)
                {
                    Pips(r, infoX + 4, dy + 72, static_cast<int>(record->phase) + 1, 5, Sage());
                    Text(r, dx, dy + 104, RegionMemories::PhaseName(record->phase), Sage(), dw);
                }
            }
            else if (m_Page == Page::Journal && !supply)
            {
                const auto* definition = Quests::Find(SelectedQuest());
                const auto goal = rpg.Journal().NextObjective(SelectedQuest());
                const float progress =
                    definition->objectives.empty()
                        ? 1.f
                        : static_cast<float>(goal) / definition->objectives.size();
                Bar(r, dx + 4, dy + 89, dw - 8, 5, progress, Sage());
                Text(r, dx, dy + 108, rpg.Journal().Status(SelectedQuest()), Sage(), dw);
            }
            else if (!supply)
            {
                Text(r, dx, dy + 101,
                     m_Page == Page::Crafting   ? "재료 → 연성 → 완성"
                     : m_Page == Page::Dialogue ? "말과 선택은 관계에 남습니다."
                                                : RpgProgress::FocusName(rpg.Build().focus),
                     accent, dw);
            }
        }
        std::string detail = option.label + "\n" + option.detail;
        if (m_Page == Page::Inventory)
        {
            detail += "\n" + context.resourceStatus;
            detail +=
                "\n" + context.playerStats + "\n" + RpgProgress::FocusEffect(rpg.Build().focus);
            detail += "\n위력 " + std::to_string(rpg.Build().power) + " · 보호 " +
                      std::to_string(rpg.Build().vitality) + " · 영성 " +
                      std::to_string(rpg.Build().spirit);
            detail += "\n약초 " + std::to_string(rpg.Herbs()) + " · 정수 " +
                      std::to_string(rpg.Essence()) + " · 회복 영약 " +
                      std::to_string(rpg.Tonics()) + " · 영혼핵 " + std::to_string(rpg.Core());
        }
        if (!m_Feedback.empty())
        {
            detail = m_Feedback + "\n\n" + detail;
        }
        if (m_Page == Page::Shop && context.economy)
        {
            detail += "\n공동 물자 운송:\n" +
                      context.economy->TransportSummary(context.marketVillage, context.society);
            detail += "\n지역 산업: " +
                      std::string(VillageEconomy::Industry(context.marketVillage).specialty) +
                      "\n주민 소비와 30초 생산에 따라 재고·시세가 바뀝니다. 이웃의 협력이 생산을 "
                      "돕습니다.";
            detail += "\n다음 생산·소비 " +
                      std::to_string(static_cast<int>(std::ceil(context.economy->NextCycle()))) +
                      "초";
            const auto* market = context.economy->At(context.marketVillage);
            if (market)
            {
                detail += "\n직전 생산/소비: 약초 " + std::to_string(market->produced[0]) + "/" +
                          std::to_string(market->consumed[0]) + " · 정수 " +
                          std::to_string(market->produced[1]) + "/" +
                          std::to_string(market->consumed[1]) + " · 영약 " +
                          std::to_string(market->produced[2]) + "/" +
                          std::to_string(market->consumed[2]);
            }
        }
        if (m_Page == Page::Journal && !supply)
        {
            const std::string id = SelectedQuest();
            const auto& definition = *Quests::Find(id);
            detail += "\n보상: " + rpg.Journal().RewardText(id) + "\n" + definition.description;
            for (std::size_t i = 0; i < definition.objectives.size(); ++i)
            {
                detail += "\n" + rpg.Journal().ObjectiveText(id, i);
            }
            if (id == QuestIds::Erin)
            {
                detail += '\n';
                detail += rpg.Objective();
            }
        }
        const std::string selectionKey =
            std::to_string(static_cast<int>(m_Page)) + ":" + std::to_string(selected) + ":" +
            std::to_string(m_QuestIndex) + ":" + std::to_string(m_RegionIndex) + ":" +
            std::to_string(m_QuantityIndex);
        if (selectionKey != m_DetailSelection)
        {
            m_DetailSelection = selectionKey;
            m_DetailScroll = 0;
        }
        if (m_DetailText != detail || m_DetailWidth != dw)
        {
            m_DetailText = detail;
            m_DetailWidth = dw;
            m_DetailLines = Wrap(r, detail, dw - 12);
        }
        const float textY = dy + heroH + 10;
        const int lineCount = (std::max)(1, static_cast<int>((bottom - 24 - textY) / 20));
        m_DetailPageLines = lineCount;
        m_DetailScroll = (std::max)(
            0, (std::min)(m_DetailScroll, static_cast<int>(m_DetailLines.size()) - lineCount));
        for (int i = 0;
             i < lineCount && m_DetailScroll + i < static_cast<int>(m_DetailLines.size()); ++i)
        {
            Text(r, dx, textY + i * 20, m_DetailLines[m_DetailScroll + i], Paper(), dw - 12);
        }
        if (static_cast<int>(m_DetailLines.size()) > lineCount)
        {
            Text(r, dx, bottom - 4,
                 "PgUp / PgDn  자세히  " + std::to_string(m_DetailScroll + 1) + "/" +
                     std::to_string(m_DetailLines.size()),
                 Muted(), dw, .8f);
        }
        r.Line({x + 20, y + h - 56}, {x + w - 20, y + h - 56}, 1, Gold());
        const bool travel =
            option.action == Action::TravelCamp || option.action == Action::TravelVillage;
        Text(r, x + 22, y + h - 32,
             m_Confirm && travel ? "선택한 거점으로 이동합니다. Enter 확정 / Esc 취소"
             : m_Confirm         ? "확정 후 되돌릴 수 없습니다. Enter 다시 눌러 확정 / Esc 취소"
             : travel && option.enabled ? "거점 이동 · Enter로 목적지를 확인하세요"
             : travel                   ? "거점 이동 조건 미충족 · 상세 설명을 확인하세요"
             : option.irreversible      ? "영구 선택 · 실행 전 한 번 더 확인합니다. Enter 선택"
             : option.enabled           ? "Enter  실행"
                                        : "조건 미충족 · 상세 설명을 확인하세요",
             m_Confirm ? Danger() : Gold(), w - 44);
        Text(r, x + 22, y + h - 12,
             m_Page == Page::Exploration
                 ? "클릭 선택·재클릭 실행 · 휠 스크롤 · Tab 지도 · 우클릭 닫기"
                 : "클릭 선택·재클릭 실행 · 휠 목록/설명 · Esc/우클릭 닫기",
             Muted(), w - 44, .85f);
        m_PointerReady = true;
    }

private:

    // Small retained hit list: only tabs and visible rows, never pointers into temporary options.
    std::array<PointerHit, 32> m_PointerHits;
    std::size_t m_PointerCount = 0;
    int m_PointerWidth = 0, m_PointerHeight = 0;
    Page m_PointerPage = Page::Closed;
    bool m_PointerReady = false, m_PointerAtlas = false;
    PointerRect m_PointerList, m_PointerDetails, m_PointerContext;
    ExpeditionAtlas::Grid m_PointerGrid;

    int m_DetailScroll = 0;
    int m_DetailPageLines = 1;
    float m_DetailWidth = 0;
    std::string m_DetailText, m_DetailSelection;
    std::vector<std::string> m_DetailLines;
    std::array<bool, 6> m_TradeQuoteShown{};
    Page m_Page = Page::Closed;
    std::size_t m_Selected = 0;
    bool m_Confirm = false;
    bool m_AtlasOpen = false;
    int m_AtlasZoom = 1;
    RegionMemories::Key m_AtlasCursor{0, 0};
    std::size_t m_QuantityIndex = 0;
    std::size_t m_QuestIndex = 1;
    std::size_t m_RegionIndex = 0;
    std::string m_Feedback;
    bool m_TradeQuotesReady = false;
    int m_PatrolVillage = 0;
    bool m_EscortShown = false;
    PatrolContracts::Offer m_ShownEscort;
    std::size_t m_ShownEscortSelection = 0;
    bool m_SupplyShown = false;
    VillageSupply::Request m_ShownSupply;
    bool m_CampSupplyShown = false;
    CampSupply::Offer m_ShownCampSupply;
    std::size_t m_CampSupplyRegionIndex = 0, m_CampSupplySelection = 0;
    std::array<VillageTrade::Quote, 6> m_TradeQuotes;
};
