#pragma once

#include "GameUi.h"
#include "WorldServices.h"
#include "VillageSupply.h"
#include "WorldAtmosphere.h"
#include "SupplyGuide.h"
#include "NpcGuide.h"
#include "CalamityGuide.h"
#include "CampRest.h"
#include "ExpeditionReport.h"
#include "WorldHudControls.h"
#include "ResourceRegrowth.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

struct WorldMinimapSpan
{
    int column, row, length;
    Color tint;
};

struct WorldNearbyResident
{
    bool valid = false;
    unsigned id = 0;
    float screenX = 0, screenY = 0, scale = 1;
    std::string name, activity;
};

struct WorldNearbyResource
{
    bool valid = false, herb = false, growing = false;
    ResourceRegrowth::Key key;
    int remaining = 0;
    float screenX = 0, screenY = 0, scale = 1;
};

// Borrow only stable strings and minimap spans for this draw call; large world data is not copied.
struct WorldHudFrame
{
    const std::string& notice;
    const std::string& fpsLabel;
    const std::vector<WorldMinimapSpan>& minimapSpans;
    const SupplyGuide::View& supplyGuide;
    const NpcGuide::View& npcGuide;
    const PatrolContracts::Guide& patrolGuide;
    int width = 1280, height = 800;
    std::int64_t chunkX = 0, chunkY = 0;
    std::size_t loadedChunks = 0;
    bool showVillageMap = false, showMinimap = true;
    bool showHelp = false, showDiagnostics = false, showJournal = false, menuOpen = false;
    bool showLivingWorld = false;
    bool roadAlert = false;
    bool convoyBattle = false;
    bool cargoRecovery = false;
    int selectedResident = -1;
    float noticeTimer = 0;
    float tonicFeedback = 0;
    float restRemaining = 0;
    int restVillage = -1;
    const ExpeditionReport::Summary* expeditionSummary = nullptr;
    const WorldHudControls* hudControls = nullptr;
    const WorldNearbyResident* nearbyResident = nullptr;
    const WorldNearbyResource* nearbyResource = nullptr;
    bool hasExpeditionSummary = false, skillCombat = false;
    int trackedBoss = -1, victoryBoss = -1;
    unsigned victoryCount = 0;
    float victoryRemaining = 0;
    WorldAtmosphere::View atmosphere;
    bool detailedAtmosphere = true;
};

// Presentation has no access to the owning Prototype or to mutable gameplay state.
class WorldHud : private WorldHudFrame
{
public:

    WorldHud(WorldServices queries, const WorldHudFrame& frame)
        : WorldHudFrame(frame), services(queries), legacy(queries.State())
    {
    }

    void DrawWorld(Renderer& r) const
    {
        if (nearbyResident && nearbyResident->valid && !menuOpen && !showHelp && !showLivingWorld &&
            !showJournal && !showDiagnostics && width >= 480 && height >= 480)
        {
            GameUi::Ring(r, nearbyResident->screenX, nearbyResident->screenY,
                         12 * nearbyResident->scale, GameUi::Sage(), 12);
            GameUi::Icon(r, GameUi::Glyph::Talk,
                         nearbyResident->screenX - 16 * nearbyResident->scale,
                         nearbyResident->screenY - 46 * nearbyResident->scale,
                         8 * nearbyResident->scale, GameUi::Sage());
        }
        if (nearbyResource && nearbyResource->valid && !menuOpen && !showHelp && !showLivingWorld &&
            !showJournal && !showDiagnostics && width >= 480 && height >= 480)
        {
            const auto tint = nearbyResource->growing ? GameUi::Muted()
                              : nearbyResource->herb  ? GameUi::Sage()
                                                      : GameUi::Violet();
            GameUi::Ring(r, nearbyResource->screenX, nearbyResource->screenY,
                         11 * nearbyResource->scale, tint, 12);
            GameUi::Icon(r, nearbyResource->herb ? GameUi::Glyph::Herb : GameUi::Glyph::Crystal,
                         nearbyResource->screenX,
                         nearbyResource->screenY - 30 * nearbyResource->scale,
                         9 * nearbyResource->scale, tint);
        }
        DrawInterface(r);
        const auto* boss = ActiveBoss();
        const bool victory = !boss && victoryRemaining > 0 && BossJournal::Valid(victoryBoss);
        const auto calamity = CalamityGuide::Evaluate(services);
        if (boss)
        {
            DrawBossEncounter(r, *boss, calamity);
            if (calamity.urgent && width >= 1100)
            {
                DrawCalamityGuide(r, calamity, true);
            }
        }
        else if (calamity.urgent)
        {
            DrawCalamityGuide(r, calamity);
        }
        else if (restRemaining > 0)
        {
            DrawRestGuide(r);
        }
        else if (victory)
        {
            DrawBossVictory(r);
        }
        else if (roadAlert && patrolGuide.active)
        {
            DrawPatrolGuide(r);
        }
        else if (expeditionSummary)
        {
            DrawExpeditionReport(r);
        }
        else if (npcGuide.active)
        {
            DrawNpcGuide(r);
        }
        else if (patrolGuide.active)
        {
            DrawPatrolGuide(r);
        }
        else if (supplyGuide.step != SupplyGuide::Step::None)
        {
            DrawSupplyGuide(r);
        }
        else if (trackedBoss >= 0 && services.BossTarget(trackedBoss).valid)
        {
            DrawBossGuide(r);
        }
        else
        {
            DrawFarmingGuide(r);
        }
        if ((calamity.urgent || (!boss && !victory)) && (showMinimap || showVillageMap))
        {
            DrawLevelMap(r, calamity);
        }
        if (!calamity.urgent && !boss && !victory)
        {
            DrawCalamityStatus(r, calamity);
            DrawQuestTracker(r);
        }
        DrawHudControls(r);
    }

    static Color BossArenaColor(const LegacyState& legacy, int index)
    {
        if (legacy.journey.StageTwo() && index == 2 && !legacy.combat.FinalSealOpen())
        {
            return Color(.55f, .35f, .8f);
        }
        if (legacy.combat.BossArenaDefeated(index))
        {
            return Color(.58f, .74f, .55f);
        }
        return legacy.combat.bossAwakened ? Color(.95f, .36f, .28f) : Color(.67f, .53f, .78f);
    }

    static bool SaveWarningVisible(const LegacyState& state)
    {
        return !state.CanSave() || state.saveStatus.find("오류") != std::string::npos ||
               state.saveStatus.find("실패") != std::string::npos;
    }

    void DrawSaveWarning(Renderer& r) const
    {
        if (!SaveWarningVisible(legacy))
        {
            return;
        }
        const auto bounds = WorldHudControls::SaveWarning(width);
        const float w = bounds.w, x = bounds.x;
        GameUi::Panel(r, x, 8, w, 42, GameUi::Danger());
        GameUi::Icon(r, GameUi::Glyph::Lock, x + 18, 29, 10, GameUi::Danger());
        GameUi::Text(r, x + 38, 35, legacy.saveStatus, GameUi::Danger(), w - 50);
    }

    void DrawLivingWorldStatus(Renderer& r) const
    {
        if (!showLivingWorld || showHelp || width < 480 || height < 480)
        {
            return;
        }
        using namespace GameUi;
        r.Rect(0, 0, static_cast<float>(width), static_cast<float>(height),
               Color(.015f, .025f, .035f, .86f));
        const float w = (std::min)(820.f, width - 40.f), h = (std::min)(470.f, height - 40.f);
        const float x = (width - w) / 2, y = (height - h) / 2;
        Panel(r, x, y, w, h, Sage());
        Icon(r, Glyph::Compass, x + 28, y + 29, 15, Sage());
        Text(r, x + 56, y + 34, "살아 있는 세계 · 현황 관측", Paper(), w - 76, 1.15f);
        const auto& world = legacy.livingWorld;
        Text(r, x + 22, y + 64,
             "야생 세대 " + std::to_string(world.Generation()) + " · 몬스터 체력 배율 " +
                 std::to_string(world.Toughness()).substr(0, 5) + " · 공격 배율 " +
                 std::to_string(world.Strength()).substr(0, 5),
             Gold(), w - 44, .85f);
        Text(r, x + 22, y + 96, RaidStatus(world.champion, "배회 지배자"), Paper(), w - 44, .85f);
        Text(r, x + 22, y + 124, RaidStatus(world.calamity, "재앙의 마왕"), Danger(), w - 44, .85f);
        Text(r, x + 22, y + 160, "마을 순찰대 · 실제 사냥 성공으로 성장", Sage(), w - 44);
        for (unsigned i = 0; i < world.hunters.size(); ++i)
        {
            const auto& hunter = world.hunters[i];
            if (i % 2 == 0)
            {
                r.Rect(x + 16, y + 172 + i * 23, w - 32, 22, Color(.12f, .17f, .18f, .6f));
            }
            Icon(r, Glyph::Blade, x + 30, y + 184 + i * 23, 8, hunter.weapon ? Gold() : Muted());
            Text(r, x + 46, y + 190 + i * 23,
                 std::string(VillageSociety::Name(i)) + " · Lv." + std::to_string(hunter.Level()) +
                     " · " + hunter.WeaponName() + "+" + std::to_string(hunter.weapon) +
                     " · 사냥 " + std::to_string(hunter.kills) + " · 공격 " +
                     std::to_string(static_cast<unsigned>(hunter.Damage())),
                 Paper(), w - 68, .85f);
        }
        const auto& society = legacy.society;
        Text(r, x + 22, y + h - 72,
             "주민 " + std::to_string(society.residents.size()) + " · 관계 " +
                 std::to_string(society.bonds.All().size()) + "쌍 · 교류 " +
                 std::to_string(society.conversations) + "회 · 편지 도착 " +
                 std::to_string(society.lettersDelivered),
             Sage(), w - 44, .78f);
        const auto& recovery = legacy.cargoRecovery;
        const std::string transport =
            legacy.convoyAmbush.Active()
                ? "습격자 " + std::to_string(legacy.convoyAmbush.battle.enemies.size()) + "명"
            : legacy.roadEvents.Active()    ? "도로 정비 중"
            : recovery.Active()             ? "화물 수습 중"
            : legacy.patrolContracts.Busy() ? "호송 협력 중"
                                            : "호위 배정 없음";
        Text(r, x + 22, y + h - 49,
             "물자길 · " + transport + " · 미인계 " + std::to_string(recovery.Outstanding()) +
                 "개 · 직접 운반 " + std::to_string(recovery.Carried()) + "개",
             Muted(), w - 44, .78f);
        Text(r, x + 22, y + h - 18,
             "Y / Esc 접기 · T 순찰 의뢰 · 의뢰 뒤에도 세계는 계속 변합니다.", Gold(), w - 44, .8f);
    }

private:

    void DrawHudControls(Renderer& r) const
    {
        if (!hudControls || hudControls->Hovered() < 0 || menuOpen || showHelp || showLivingWorld ||
            showJournal || showDiagnostics || width < 480 || height < 480)
        {
            return;
        }
        using namespace GameUi;
        const int action = hudControls->Hovered();
        const auto button = WorldHudControls::Button(action, width, height);
        r.Rect(button.x, button.y, button.w, 2, Paper());
        r.Rect(button.x, button.y + button.h - 2, button.w, 2, Paper());
        r.Rect(button.x, button.y, 2, button.h, Paper());
        r.Rect(button.x + button.w - 2, button.y, 2, button.h, Paper());
        std::string title, effect, cost, status;
        const auto& combat = legacy.combat;
        const bool writable = legacy.CanSave(), alive = !combat.PlayerDead();
        bool ready = false;
        if (action < WorldHudControls::SkillCount)
        {
            const auto id = static_cast<PlayerSkills::Id>(action);
            const int rank = legacy.skills.Rank(id);
            const float cooldown = legacy.skills.Remaining(id);
            title = std::string(PlayerSkills::Name(id)) + " · " + PlayerSkills::Key(id);
            effect = PlayerSkills::Description(id, (std::max)(1, rank));
            cost = "마력 " + std::to_string(static_cast<int>(PlayerSkills::Cost(id))) +
                   " · 기본 대기 " + std::to_string(static_cast<int>(PlayerSkills::Cooldown(id))) +
                   "초";
            ready = writable && alive && rank > 0 && cooldown <= 0 &&
                    legacy.skills.Mana() >= PlayerSkills::Cost(id) && skillCombat;
            status = !writable   ? "저장 상태 잠김"
                     : !alive    ? "쓰러진 동안에는 사용할 수 없습니다"
                     : rank == 0 ? "K에서 스킬을 먼저 배우세요"
                     : cooldown > 0
                         ? "재충전 " + std::to_string(static_cast<int>(std::ceil(cooldown))) + "초"
                     : legacy.skills.Mana() < PlayerSkills::Cost(id) ? "마력이 부족합니다"
                     : !skillCombat ? "사냥터·실제 호송 교전에서 사용하세요"
                                    : "클릭으로 사용 · 대상과 진로 조건을 확인하세요";
        }
        else if (action == WorldHudControls::Tonic)
        {
            title = "회복 영약 · 4";
            effect = "클릭하면 영약 1개로 체력을 회복합니다. 가득 차면 소모하지 않습니다.";
            cost = "회복 40 + 영성×3 · 보유 " + std::to_string(legacy.rpg.Tonics()) + "개";
            ready =
                writable && alive && legacy.rpg.Tonics() > 0 && combat.health < combat.MaxHealth();
            status = !writable                             ? "저장 상태 잠김"
                     : !alive                              ? "쓰러진 동안에는 사용할 수 없습니다"
                     : combat.health >= combat.MaxHealth() ? "체력이 가득 찼습니다"
                     : !legacy.rpg.Tonics()                ? "C 제작 · B 교역소에서 준비하세요"
                                            : "클릭 또는 4로 사용 · 누르고 있어도 한 번만 사용";
        }
        else if (action == WorldHudControls::Rest)
        {
            title = "거점 휴식 · 5";
            effect = "안전한 마을·정착 야영지에서 체력을 회복합니다. 이동·위험 시 중단됩니다.";
            cost = "4게임초 대기 · 완료 전에는 부분 회복하지 않습니다";
            ready = writable && alive && restRemaining > 0;
            status = !writable           ? "저장 상태 잠김"
                     : !alive            ? "쓰러진 동안에는 사용할 수 없습니다"
                     : restRemaining > 0 ? "클릭 또는 5로 휴식을 중단합니다"
                     : combat.health >= combat.MaxHealth()
                         ? "체력이 가득 찼습니다"
                         : "클릭하면 현재 거점의 안전 조건을 확인합니다";
        }
        else if (action == WorldHudControls::Report)
        {
            title = "최근 원정 귀환 요약 · 6";
            effect = "최근 외출의 처치 기록·레벨·무기 단계와 소지품 증감을 확인합니다.";
            cost = "소지품 증감에는 사용·제작·거래가 포함됩니다";
            ready = hasExpeditionSummary;
            status = ready ? "클릭 또는 6으로 다시 보기·접기"
                           : "원정을 다녀오면 이번 실행의 기록이 남습니다";
        }
        else if (action == WorldHudControls::Talk)
        {
            title = nearbyResident ? nearbyResident->name + " · 직접 대화" : "주민 대화";
            effect =
                "이름을 클릭하면 해당 주민의 대화창을 엽니다. E는 기존 주변 상호작용을 따릅니다.";
            cost = nearbyResident ? nearbyResident->activity : "가까운 주민이 필요합니다";
            ready = nearbyResident && nearbyResident->valid;
            status = ready ? "2.4타일 안의 현재 주민과 대화합니다" : "주민에게 조금 더 다가가세요";
        }
        else
        {
            const bool herb = nearbyResource && nearbyResource->herb;
            const bool growing = nearbyResource && nearbyResource->growing;
            const unsigned count = herb ? legacy.rpg.Herbs() : legacy.rpg.Essence();
            const unsigned capacity = VillageTrade::Capacity(herb ? VillageTrade::Item::Herb
                                                                  : VillageTrade::Item::Essence);
            title =
                std::string(herb ? "약초" : "정수") + (growing ? " · 재생 정보" : " · 클릭 채집");
            effect = "표시된 자원 하나를 확인합니다. 성숙 자원은 기존 채집 규칙으로 재료 1개를 "
                     "얻습니다.";
            cost = "보유 " + std::to_string(count) + " · 재생 " + (herb ? "3분" : "6분");
            ready = nearbyResource && nearbyResource->valid && writable && alive && !growing &&
                    count < capacity;
            status = growing     ? "재생까지 " + std::to_string(nearbyResource->remaining) + "초"
                     : !writable ? "저장 상태 잠김"
                     : !alive    ? "쓰러진 동안에는 채집할 수 없습니다"
                     : count >= capacity ? "재료가 가득 찼습니다 · C 제작"
                                         : "클릭으로 1개 채집 · E는 기존 주변 상호작용";
        }
        const auto box = WorldHudControls::Tooltip(action, width, height);
        Panel(r, box.x, box.y, box.w, box.h, ready ? Sage() : Gold());
        Text(r, box.x + 14, box.y + 26, title, Paper(), box.w - 28, .95f);
        const auto lines = Wrap(r, effect, box.w - 28);
        for (std::size_t i = 0; i < (std::min)(std::size_t(2), lines.size()); ++i)
        {
            Text(r, box.x + 14, box.y + 48 + i * 18, lines[i], Muted(), box.w - 28, .73f);
        }
        Text(r, box.x + 14, box.y + 87, cost, Muted(), box.w - 28, .7f);
        Text(r, box.x + 14, box.y + 110, status, ready ? Sage() : Gold(), box.w - 28, .75f);
    }

    void DrawExpeditionReport(Renderer& r) const
    {
        using namespace GameUi;
        if (menuOpen || showHelp || showJournal || showDiagnostics || width < 480 || height < 480)
        {
            return;
        }
        const auto& report = *expeditionSummary;
        const bool compact = height < 620;
        const float x = 20, y = 194, w = 304;
        const auto tint = report.reason == ExpeditionReport::Reason::Defeat ? Danger() : Sage();
        Panel(r, x, y, w, compact ? 84.f : 148.f, tint);
        Icon(r, Glyph::Compass, x + 21, y + 24, 12, tint);
        Text(r, x + 42, y + 28,
             report.reason == ExpeditionReport::Reason::Defeat ? "쓰러진 원정 · 성장 보존"
                                                               : "최근 원정 귀환 요약",
             Paper(), w - 116, .85f);
        Text(r, x + w - 74, y + 27, "6 접기", tint, 62, .75f);
        const std::string growth = "일반몹 " + std::to_string(report.regularKills) + " · Lv." +
                                   std::to_string(report.before.level) + "→" +
                                   std::to_string(report.after.level) + " · 무기+" +
                                   std::to_string(report.before.weapon) + "→" +
                                   std::to_string(report.after.weapon);
        Text(r, x + 16, y + 51, growth, Paper(), w - 32, .78f);
        static const Glyph glyphs[] = {Glyph::Coin, Glyph::Herb, Glyph::Crystal, Glyph::Flask};
        for (std::size_t i = 0; i < report.changes.size(); ++i)
        {
            const float cx = x + 21 + (compact ? i * 71.f : (i % 2) * 142.f);
            const float baseline = y + 78 + (compact ? 0.f : (i / 2) * 24.f);
            const auto color = report.changes[i] < 0 ? Gold() : Sage();
            Icon(r, glyphs[i], cx, baseline - 6, 8, color);
            Text(r, cx + 11, baseline, ExpeditionReport::Change(report.changes[i]), color,
                 compact ? 43.f : 110.f, .75f);
        }
        if (!compact)
        {
            Text(r, x + 16, y + 126, "이번 실행의 소지품 증감 · 소비/거래 포함", Muted(), w - 32,
                 .7f);
            Text(r, x + 16, y + 143, "5 휴식 · L 보고 · O 다음 원정", tint, w - 32, .75f);
        }
    }

    void DrawRestGuide(Renderer& r) const
    {
        using namespace GameUi;
        if (menuOpen || showHelp || showJournal || showDiagnostics || width < 480 || height < 480)
        {
            return;
        }
        const bool compact = height < 620;
        const float x = 20, y = 194, w = 304;
        Panel(r, x, y, w, compact ? 84.f : 112.f, Sage());
        Icon(r, Glyph::Home, x + 22, y + 24, 12, Sage());
        Text(r, x + 44, y + 29,
             restVillage >= 0 ? std::string(VillageSociety::Name(restVillage)) + " 휴식"
                              : "정착 야영지 휴식",
             Paper(), w - 58, .9f);
        Text(r, x + 16, y + 54,
             "회복까지 " + std::to_string(static_cast<int>(std::ceil(restRemaining))) +
                 "초 · 5 중단",
             Sage(), w - 32, .85f);
        Bar(r, x + 16, y + 68, w - 32, 4, 1 - restRemaining / CampRest::Duration, Sage());
        if (!compact)
        {
            Text(r, x + 16, y + 99, "움직임·피격·적 접근 시 중단 · 완료 시 체력 회복", Muted(),
                 w - 32, .75f);
        }
    }

    void DrawCalamityGuide(Renderer& r, const CalamityGuide::View& guide,
                           bool besideBoss = false) const
    {
        using namespace GameUi;
        if (menuOpen || showHelp || showDiagnostics || showJournal || width < 480 || height < 480)
        {
            return;
        }
        const bool exposed = guide.phase == CalamityGuide::Phase::Exposed;
        const auto tint = exposed ? Danger() : Gold();
        const bool compact = height < 620 && (besideBoss || width < 1100);
        const float w = besideBoss ? 304.f : (std::min)(500.f, width - 40.f);
        const float centerX = (width - w) / 2;
        const float x = besideBoss ? 20.f : width >= 1100 ? (std::max)(340.f, centerX) : centerX;
        const float y = besideBoss || width < 1100 ? 194.f : 20.f;
        Panel(r, x, y, w, compact ? 84.f : 132.f, tint);
        Icon(r, Glyph::Shield, x + 25, y + 25, 14, tint);
        if (guide.target)
        {
            const double dx = guide.x - services.WorldX(), dy = guide.y - services.WorldY();
            const double sx = dx - dy, sy = (dx + dy) * .5, length = std::hypot(sx, sy);
            if (length > .01)
            {
                r.Line({x + 25, y + 25},
                       {x + 25 + static_cast<float>(sx / length) * 17,
                        y + 25 + static_cast<float>(sy / length) * 17},
                       2, Sage());
            }
        }
        Text(r, x + 51, y + 28, guide.title, Paper(), w - 67, 1.05f);
        Text(r, x + 16, y + 54, guide.task, tint, w - 32, .9f);
        Text(r, x + 16, y + 78, guide.direction, Muted(), w - 32, .8f);
        if (!compact)
        {
            Text(r, x + 16, y + 103,
                 exposed ? "파동 갱신 " + std::to_string(guide.stormSeconds) +
                               "초 · 붉은 바닥 예고를 피하세요"
                         : "출현 장소가 확보되면 침공합니다 · Y 세계 현황",
                 Paper(), w - 32, .8f);
            Text(r, x + 16, y + 124,
                 exposed ? "생존 우선 · 의뢰·인물·보급 추적은 유지됩니다"
                         : "광장과 성문 안쪽에서 다음 원정을 준비하세요",
                 Sage(), w - 32, .75f);
        }
    }

    void DrawCalamityStatus(Renderer& r, const CalamityGuide::View& guide) const
    {
        if (guide.phase == CalamityGuide::Phase::None || menuOpen || showHelp || showDiagnostics ||
            showJournal || width < 1100 || height < 480)
        {
            return;
        }
        using namespace GameUi;
        const float w = 420, x = (width - w) / 2;
        const auto tint = guide.phase == CalamityGuide::Phase::Sheltered ? Sage() : Gold();
        Panel(r, x, 20, w, 70, tint);
        Icon(r, Glyph::Shield, x + 23, 43, 12, tint);
        Text(r, x + 46, 47, guide.title, Paper(), w - 62, .9f);
        Text(r, x + 16, 76, guide.task, tint, w - 32, .8f);
    }

    std::string RaidStatus(const LivingWorld::Raid& raid, const char* name) const
    {
        const double now = legacy.regrowth.Elapsed();
        const auto seconds = static_cast<long long>(
            std::ceil((std::max)(0.0, (raid.active ? raid.until : raid.due) - now)));
        if (!raid.active)
        {
            return std::string(name) + " · 다음 침공 " + std::to_string(seconds) + "초";
        }
        return std::string(name) + " · 월드 (" +
               std::to_string(std::llround(raid.region.first * 80.0 + raid.x)) + "," +
               std::to_string(std::llround(raid.region.second * 80.0 + raid.y)) + ") · 퇴각 " +
               std::to_string(seconds) + "초";
    }

    void DrawBossVictory(Renderer& r) const
    {
        using namespace GameUi;
        if (showHelp || showDiagnostics || showJournal || width < 480 || height < 480)
        {
            return;
        }
        const bool compact = width < 1100 && height < 540;
        const float w = (std::min)(500.f, width - 40.f), x = (width - w) / 2;
        const float y = width >= 1100 ? 20.f : 194.f;
        const Color tint(1, .8f, .4f, (std::min)(1.f, victoryRemaining / .4f), .4f);
        Panel(r, x, y, w, compact ? 84.f : 120.f, tint);
        BossSigil(r, x + 43, y + 42, 27,
                  legacy.combat.StageTwo() && victoryBoss == 2 ? 3 : victoryBoss, tint);
        Text(r, x + 87, y + 25, "수호자 토벌", tint, w - 103, .9f);
        Text(r, x + 87, y + 50, BossJournal::Name(legacy.combat.StageTwo(), victoryBoss), Paper(),
             w - 103, 1.15f);
        Pips(r, x + 91, y + 68, static_cast<int>(victoryCount), 3, tint);
        Text(r, x + 143, y + 74, "현재 지역 " + std::to_string(victoryCount) + " / 3", Sage(),
             w - 159, .85f);
        if (!compact)
        {
            const int next = trackedBoss >= 0 ? trackedBoss : BossJournal::Next(legacy.combat);
            const auto target = BossJournal::Goal(legacy.combat, next);
            Text(r, x + 18, y + 101, "다음: " + std::string(target.name) + " · P 공략 수첩", Gold(),
                 w - 36, .85f);
        }
    }

    void DrawBossGuide(Renderer& r) const
    {
        using namespace GameUi;
        if (showHelp || showDiagnostics || showJournal || width < 480 || height < 480)
        {
            return;
        }
        const auto target = services.BossTarget(trackedBoss);
        const bool compact = height < 540;
        const float x = 20, y = 194, w = 304;
        Panel(r, x, y, w, compact ? 80.f : 106.f, Gold());
        const auto goal = BossJournal::Goal(legacy.combat, trackedBoss);
        const float dx = static_cast<float>(target.x - services.WorldX());
        const float dy = static_cast<float>(target.y - services.WorldY());
        const float sx = dx - dy, sy = (dx + dy) * .5f;
        const float length = std::hypot(sx, sy), cx = x + 25, cy = y + 25;
        Ring(r, cx, cy, 13, Gold(), 12);
        if (length > .01f)
        {
            const Point tip{cx + sx / length * 11, cy + sy / length * 11};
            r.Line({cx, cy}, tip, 2, Gold());
            r.Triangle(tip,
                       {tip.x - sx / length * 6 - sy / length * 4,
                        tip.y - sy / length * 6 + sx / length * 4},
                       {tip.x - sx / length * 6 + sy / length * 4,
                        tip.y - sy / length * 6 - sx / length * 4},
                       Gold());
        }
        Text(r, x + 47, y + 29,
             goal.seal                                    ? "봉인 장치 해제"
             : trackedBoss == LevelOneMap::BossArenaCount ? "다음 여정"
                                                          : "토벌 길잡이",
             Gold(), w - 65);
        Text(r, x + 16, y + 51, target.name, Paper(), w - 32);
        Text(r, x + 16, y + 72, services.BossDirection(trackedBoss), Muted(), w - 32, .8f);
        if (!compact)
        {
            Text(r, x + 16, y + 96, "P  대상 선택 · Enter 길잡이 설정/해제", Gold(), w - 32, .8f);
        }
    }

    const LevelOneCombat::Enemy* ActiveBoss() const
    {
        if (!services.InHunting())
        {
            return nullptr;
        }
        const int arena = LevelOneMap::BossArenaAt(services.CombatX(), services.CombatY());
        const LevelOneCombat::Enemy* found = nullptr;
        for (const auto& enemy : legacy.combat.enemies)
        {
            if (enemy.boss && enemy.health > 0 && enemy.bossArena == arena &&
                (enemy.worldBoss
                     ? std::hypot(enemy.x - services.CombatX(), enemy.y - services.CombatY()) < 16
                     : legacy.combat.bossAwakened) &&
                !(legacy.journey.StageTwo() && arena == 2 && !legacy.combat.FinalSealOpen()))
            {
                if (!found || enemy.worldBoss > found->worldBoss)
                {
                    found = &enemy;
                }
            }
        }
        return found;
    }

    void DrawBossEncounter(Renderer& r, const LevelOneCombat::Enemy& boss,
                           const CalamityGuide::View& calamity) const
    {
        using namespace GameUi;
        if (showHelp || showDiagnostics || showJournal || width < 480 || height < 480)
        {
            return;
        }
        const float w = (std::min)(500.f, width - 40.f);
        const float x =
            calamity.urgent && width >= 1100 ? (std::max)(340.f, (width - w) / 2) : (width - w) / 2;
        const float y = width >= 1100 ? 20.f : 194.f;
        const bool compact = width < 1100 && height < 540;
        const bool enraged = boss.health <= boss.maxHealth * .5f;
        const Color tint = enraged ? Danger() : Gold();
        Panel(r, x, y, w, compact ? 80.f : 112.f, tint);
        std::string name = boss.worldBoss == 2 ? "재앙의 마왕 · 피신 권고"
                           : boss.worldBoss == 1
                               ? "배회 지배자 · 반복 침공"
                               : BossJournal::Name(legacy.journey.StageTwo(), boss.bossArena);
        if (calamity.urgent && compact)
        {
            name += " · R 귀환";
        }
        Icon(r, Glyph::Crystal, x + 19, y + 23, 10, tint);
        Text(r, x + 38, y + 28, name, Paper(), w - 160);
        Text(
            r, x + w - 116, y + 28,
            calamity.urgent
                ? std::string(calamity.phase == CalamityGuide::Phase::Exposed ? "퇴각 " : "재앙 ") +
                      std::to_string(calamity.seconds) + "초"
            : enraged ? "2단계 · 각성"
                      : "1단계 · 탐색",
            tint, 105, .8f);
        Bar(r, x + 16, y + 39, w - 32, 9, boss.health / boss.maxHealth, tint);
        r.Rect(x + w / 2, y + 37, 1, 13, Paper());
        const bool warning = boss.telegraph > 0;
        const bool charging = boss.chargeRemaining > 0;
        const bool recovery =
            !warning && !charging &&
            boss.attackCooldown > BossAttackTiming::Cooldown - BossAttackTiming::Recovery;
        const std::string intent = warning
                                       ? std::string("예고 · ") + BossTactics::Name(boss.pattern)
                                   : charging ? "돌진 중 · 진로에서 벗어나세요"
                                   : recovery ? "공격 후 빈틈 · 지금 반격하세요"
                                              : "거리 조절 · 다음 공격을 준비합니다";
        Text(r, x + 16, y + 70, intent, warning || charging ? Danger() : Sage(), w - 32, .9f);
        if (!compact)
        {
            Text(r, x + 16, y + 94,
                 calamity.urgent       ? calamity.task
                 : warning || charging ? BossTactics::Advice(boss.pattern)
                                       : "Space 회피  ·  F 공명 파열  ·  X 보호막",
                 Muted(), w - 32, .85f);
        }
        Bar(r, x + 16, y + (compact ? 75 : 102), w - 32, 2,
            warning ? 1 - boss.telegraph / BossAttackTiming::Windup : 0, Danger());
    }

    void DrawLevelMap(Renderer& r, const CalamityGuide::View& calamity) const
    {
        if (menuOpen || showHelp)
        {
            return;
        }
        if (showVillageMap || !LevelOneMap::Contains(services.CombatX(), services.CombatY()))
        {
            DrawVillageGuide(r);
            return;
        }
        if (!showMinimap || width < 580 || height < 400 || showJournal)
        {
            return;
        }

        float x = static_cast<float>(width) - 176;
        float y = 20;
        GameUi::Panel(r, x - 24, y, 180, 206);
        r.Text(x, y + 21, legacy.journey.Away() ? "원정 사냥터" : "잿빛 마을과 숲",
               Color(.76f, .79f, .64f));

        constexpr float scale = 128.f / LevelOneMap::Size;
        for (const auto& span : minimapSpans)
        {
            r.Rect(x + span.column * scale, y + 32 + span.row * scale, span.length * scale, scale,
                   span.tint);
        }

        const auto marker = [&](double tileX, double tileY, float radius, Color tint)
        {
            r.Ellipse(x + static_cast<float>(tileX + .5) * scale,
                      y + 32 + static_cast<float>(tileY + .5) * scale, radius, radius, tint);
        };
        if (!legacy.journey.Away())
        {
            marker(LevelOneMap::VillageEast, LevelOneMap::EastGateY, 4, Color(.98f, .78f, .32f));
            marker(LevelOneMap::SouthGateX, LevelOneMap::VillageSouth, 4, Color(.98f, .78f, .32f));
        }
        for (int i = 0; i < LevelOneMap::BossArenaCount; ++i)
        {
            const auto arena = LevelOneMap::BossArena(i);
            marker(arena.x, arena.y, 4, BossArenaColor(i));
        }
        const auto bossTarget = services.BossTarget(trackedBoss);
        const double bx = bossTarget.x - legacy.journey.OriginX(),
                     by = bossTarget.y - legacy.journey.OriginY();
        if (trackedBoss >= 0 && bossTarget.valid && LevelOneMap::Contains(bx, by))
        {
            GameUi::Ring(r, x + static_cast<float>(bx + .5) * scale,
                         y + 32 + static_cast<float>(by + .5) * scale, 7, GameUi::Gold(), 12);
        }
        if (npcGuide.target)
        {
            const double nx = npcGuide.x - legacy.journey.OriginX();
            const double ny = npcGuide.y - legacy.journey.OriginY();
            if (LevelOneMap::Contains(nx, ny))
            {
                marker(nx, ny, 5, GameUi::Sage());
            }
        }
        else if (supplyGuide.target)
        {
            const double sx = supplyGuide.x - legacy.journey.OriginX();
            const double sy = supplyGuide.y - legacy.journey.OriginY();
            if (LevelOneMap::Contains(sx, sy))
            {
                marker(sx, sy, 4, GameUi::Gold());
            }
        }
        if (!legacy.journey.StageTwo())
        {
            for (const auto* raid : {&legacy.livingWorld.champion, &legacy.livingWorld.calamity})
            {
                if (raid->active && raid->region == legacy.journey.ActiveRegion())
                {
                    GameUi::Icon(
                        r, GameUi::Glyph::Star, x + static_cast<float>(raid->x + .5) * scale,
                        y + 32 + static_cast<float>(raid->y + .5) * scale, 6,
                        raid == &legacy.livingWorld.calamity ? GameUi::Danger() : GameUi::Gold());
                }
            }
        }
        if (calamity.urgent && calamity.target)
        {
            marker(calamity.x, calamity.y, 4, GameUi::Sage());
            GameUi::Ring(r, x + static_cast<float>(calamity.x + .5) * scale,
                         y + 32 + static_cast<float>(calamity.y + .5) * scale, 7, GameUi::Sage(),
                         12);
        }
        marker(services.CombatX(), services.CombatY(), 3, Color(1, .97f, .85f));
        if (RegionMemories::External(legacy.journey.ActiveRegion()))
        {
            marker(40, 40, 5, Color(.3f, .85f, .9f));
        }
        const auto target = services.QuestTarget(legacy.rpg.Journal().Tracked());
        const double tx = target.x - legacy.journey.OriginX(),
                     ty = target.y - legacy.journey.OriginY();
        if (target.valid && LevelOneMap::Contains(tx, ty))
        {
            marker(tx, ty, 5, Color(.78f, .53f, 1));
        }

        const auto legend =
            r.FitText(calamity.urgent && calamity.target            ? "연녹 대피 / 붉은 재앙"
                      : npcGuide.active                             ? "연녹 인물 / 보라 의뢰"
                      : supplyGuide.step != SupplyGuide::Step::None ? "금색 물자 / 보라 의뢰"
                      : trackedBoss >= 0                            ? "금색 토벌 / 보라 의뢰"
                                                                    : "보라 의뢰 / 청록 신호대",
                      148);
        r.Text(x - 10, y + 181, legend.c_str(), GameUi::Muted());
        GameUi::Text(r, x - 10, y + 199, "Y 침공 · N 접기 · M 경로", GameUi::Gold(), 158, .8f);
    }

    void DrawVillageGuide(Renderer& r) const
    {
        using namespace GameUi;
        if (menuOpen || showHelp || width < 580 || showJournal || height < 480)
        {
            return;
        }
        const bool expanded = showVillageMap && width >= 850;
        const float w = expanded ? 298.f : 180.f, x = width - w - 20.f, y = 20;
        Panel(r, x, y, w, expanded ? 298.f : 206.f);
        Icon(r, Glyph::Compass, x + 20, y + 22, 12, Gold());
        Text(r, x + 40, y + 28, expanded ? "일곱 마을의 길" : "여행자의 나침반", Paper(), w - 52);
        const int current = VillageSociety::At(services.WorldX(), services.WorldY());
        const auto target = services.QuestTarget(legacy.rpg.Journal().Tracked());
        const int destination = target.valid ? VillageSociety::At(target.x, target.y) : -1;
        if (!expanded)
        {
            Ring(r, x + 90, y + 92, 39, Gold(), 24);
            Text(r, x + 84, y + 47, "N", Muted(), 20, .8f);
            Icon(r, Glyph::Compass, x + 90, y + 92, 30, Sage());
            for (int i = 0; i < VillageSociety::VillageCount; ++i)
            {
                Diamond(r, x + 24 + i * 22, y + 151, i == current ? 4.f : 2.f,
                        i == destination ? Violet()
                        : i == current   ? Sage()
                                         : Gold());
            }
            Text(r, x + 12, y + 178, VillageSociety::Name(current), Paper(), w - 24);
            Text(r, x + 12, y + 197, "M  마을 경로 펼치기", Muted(), w - 24, .85f);
            return;
        }
        std::array<unsigned, VillageSociety::VillageCount> populations{};
        std::array<unsigned, VillageSociety::VillageCount> resting{};
        unsigned letters = 0;
        for (const auto& resident : legacy.society.residents)
        {
            ++populations[resident.village];
            resting[resident.village] +=
                resident.state == VillageSociety::State::Home &&
                legacy.society.RestReason(resident) != VillageSociety::Rest::None;
            letters += resident.state == VillageSociety::State::CourierOut;
        }
        r.Line({x + 24, y + 57}, {x + 24, y + 237}, 2, Gold());
        for (int i = 0; i < VillageSociety::VillageCount; ++i)
        {
            const float row = y + 60 + i * 30.f;
            const auto center = VillageSociety::Center(i);
            const auto distance = static_cast<std::int64_t>(
                std::hypot(services.WorldX() - center.x, services.WorldY() - center.y));
            const Color tint = i == current ? Sage() : i == destination ? Violet() : Paper();
            Diamond(r, x + 24, row, i == current ? 6.f : 3.f, tint);
            Text(r, x + 42, row + 5, VillageSociety::Name(i), tint, 126);
            Text(r, x + 172, row + 5,
                 i == current ? "머무는 곳" : std::to_string(distance) + " 타일", Muted(), 112,
                 .85f);
            Text(r, x + 42, row + 18,
                 std::to_string(populations[i]) + "명 · 휴식 " + std::to_string(resting[i]),
                 Muted(), 130, .7f);
            const auto supply =
                VillageSupply::Current(legacy.economy, legacy.rpg, legacy.society, i);
            if (supply.Available())
            {
                Icon(r,
                     supply.item == 0   ? Glyph::Herb
                     : supply.item == 1 ? Glyph::Crystal
                                        : Glyph::Flask,
                     x + 178, row + 15, 5, Sage());
                Text(r, x + 189, row + 18, "보급 " + std::to_string(supply.quantity), Sage(), 90,
                     .7f);
            }
        }
        Text(r, x + 16, y + 271,
             "배달 " + std::to_string(letters) + "  ·  이주 " +
                 std::to_string(legacy.society.migrations),
             Muted(), w - 32, .85f);
        Text(r, x + 16, y + 290, "M 접기 · L 보급/의뢰 · 보라: 목적지", Gold(), w - 32, .8f);
    }

    void DrawSupplyGuide(Renderer& r) const
    {
        using namespace GameUi;
        if (menuOpen || showHelp || showDiagnostics || (showJournal && width < 850) ||
            width < 480 || height < 480)
        {
            return;
        }
        const bool compact = height < 620 || width < 580;
        const float w = (std::min)(304.f, width - 240.f), x = 20, y = 194;
        const auto glyph = supplyGuide.step == SupplyGuide::Step::Herb      ? Glyph::Herb
                           : supplyGuide.step == SupplyGuide::Step::Essence ? Glyph::Crystal
                           : supplyGuide.step == SupplyGuide::Step::Craft   ? Glyph::Flask
                           : supplyGuide.step == SupplyGuide::Step::Secured ? Glyph::Check
                                                                            : Glyph::Compass;
        Panel(r, x, y, w, compact ? 88.f : 124.f, Gold());
        Icon(r, glyph, x + 18, y + 18, 10, Gold());
        Text(r, x + 35, y + 24, supplyGuide.title, Paper(), w - 48, .9f);
        if (!compact)
        {
            const float progress =
                supplyGuide.required ? static_cast<float>(supplyGuide.owned) / supplyGuide.required
                : supplyGuide.step == SupplyGuide::Step::Secured ? 1.f
                                                                 : 0.f;
            Bar(r, x + 18, y + 45, w - 36, 5, progress, Sage());
        }
        Text(r, x + 14, y + (compact ? 46.f : 74.f), supplyGuide.task, Paper(), w - 28, .85f);
        Text(r, x + 14, y + (compact ? 66.f : 98.f), supplyGuide.direction, Muted(), w - 28, .8f);
        Text(r, x + 14, y + (compact ? 82.f : 118.f), "수요는 계속 갱신 · U 해제", Gold(), w - 28,
             .75f);
    }

    void DrawNpcGuide(Renderer& r) const
    {
        using namespace GameUi;
        if (menuOpen || showHelp || showDiagnostics || (showJournal && width < 850) ||
            width < 480 || height < 480)
        {
            return;
        }
        const bool compact = height < 620 || width < 580;
        const float x = 20, y = 194, w = (std::min)(304.f, width - 240.f);
        Panel(r, x, y, w, compact ? 88.f : 124.f, Sage());
        const float cx = x + 24, cy = y + 25;
        Ring(r, cx, cy, 13, Sage(), 12);
        const double dx = npcGuide.x - services.WorldX(), dy = npcGuide.y - services.WorldY();
        const double sx = dx - dy, sy = (dx + dy) * .5;
        const double length = std::hypot(sx, sy);
        if (length > .01)
        {
            r.Line({cx, cy},
                   {cx + static_cast<float>(sx / length) * 11,
                    cy + static_cast<float>(sy / length) * 11},
                   2, Sage());
        }
        else
        {
            Icon(r, Glyph::Talk, cx, cy, 9, Sage());
        }
        Text(r, x + 44, y + 24, npcGuide.title, Paper(), w - 58, .9f);
        Text(r, x + 14, y + (compact ? 46.f : 55.f), npcGuide.activity, Muted(), w - 28, .8f);
        Text(r, x + 14, y + (compact ? 66.f : 82.f), npcGuide.direction,
             npcGuide.inTalkRange ? Gold() : Paper(), w - 28, .8f);
        Text(r, x + 14, y + (compact ? 82.f : 113.f), "Backspace 인물 안내 해제", Sage(), w - 28,
             .75f);
    }

    void DrawPatrolGuide(Renderer& r) const
    {
        using namespace GameUi;
        if (menuOpen || showHelp || showDiagnostics || (showJournal && width < 850) ||
            width < 480 || height < 480)
        {
            return;
        }
        const float x = 20, y = 194, w = (std::min)(304.f, width - 240.f);
        Panel(r, x, y, w, 108, Sage());
        Icon(r, Glyph::Shield, x + 18, y + 20, 11, Sage());
        const double dx = patrolGuide.x - services.WorldX(), dy = patrolGuide.y - services.WorldY();
        const double sx = dx - dy, sy = (dx + dy) * .5, length = std::hypot(sx, sy);
        if (length > .01)
        {
            r.Line({x + 18, y + 20},
                   {x + 18 + static_cast<float>(sx / length) * 13,
                    y + 20 + static_cast<float>(sy / length) * 13},
                   2, Gold());
        }
        Text(r, x + 37, y + 25, patrolGuide.title, Paper(), w - 50, .85f);
        Text(r, x + 14, y + 53, patrolGuide.task, Gold(), w - 28, .8f);
        Text(r, x + 14, y + 78, patrolGuide.direction, Muted(), w - 28, .75f);
        Text(r, x + 14, y + 99,
             convoyBattle    ? "자동 공격 · Z/X/V/Space/F · E 회수"
             : cargoRecovery ? "금빛 상자 E 회수 · 배달부에게 E 인계"
             : roadAlert     ? "두 표식에서 E 정비 · T 도로 현황"
                             : "T 순찰 의뢰 · 가까이서 E 대화",
             Sage(), w - 28, .75f);
    }

    void DrawFarmingGuide(Renderer& r) const
    {
        using namespace GameUi;
        if (menuOpen || showHelp || showDiagnostics || (showJournal && width < 850) ||
            height < 620 || width < 580)
        {
            return;
        }
        const float x = 20, y = 194, w = 304;
        const auto& combat = legacy.combat;
        const auto& memories = legacy.journey.Memories();
        std::string heading, objective, direction;
        int completed = 0, total = 0;
        Glyph glyph = Glyph::Compass;
        if (legacy.journey.StageTwo())
        {
            heading = "봉인된 연금원";
            completed = combat.SealActive(0) + combat.SealActive(1);
            total = 2;
            glyph = Glyph::Lock;
            objective = combat.bossDefeated      ? "기사대장 격파 · 입구 포털로 귀환"
                        : combat.FinalSealOpen() ? "남동쪽 기사대장 구역으로 이동"
                                                 : "수비대장 격파 후 E로 봉인 해제";
            direction = "입구 (8, 11)  /  E 귀환  ·  R 마을";
            const auto& journal = legacy.rpg.Journal();
            if (journal.Phase(QuestIds::RuinsRestoration) != Quests::Phase::Dormant)
            {
                heading = "연금원에 다시 켜는 불씨";
                completed =
                    journal.RuinsAttuned(0) + journal.RuinsAttuned(1) + journal.RuinsAttuned(2);
                total = 3;
                glyph = Glyph::Crystal;
                const auto next = journal.NextObjective(QuestIds::RuinsRestoration);
                objective = next < Quests::Find(QuestIds::RuinsRestoration)->objectives.size()
                                ? journal.ObjectiveText(QuestIds::RuinsRestoration, next)
                                : "세 불빛이 남았습니다. 에린·로웬의 후일담을 들어보세요.";
            }
            else if (combat.bossDefeated)
            {
                objective = "잿빛 게시판에서 연금원 조사 수락·보고";
            }
        }
        else if (const auto* record = memories.Tracked())
        {
            heading = memories.EventName(record->region);
            completed = static_cast<int>(record->phase) + 1;
            total = 5;
            objective = record->phase == RegionMemories::Phase::Settled
                            ? "정착 신호대에서 O 보급·방문객 / 거점 이동"
                            : memories.Objective(*record);
            direction = services.RegionDirection(memories.TrackedIndex());
        }
        else
        {
            heading = "숲의 생존술";
            total = static_cast<int>(LevelOneCombat::Lesson::Count);
            for (int i = 0; i < total; ++i)
            {
                const auto lesson = static_cast<LevelOneCombat::Lesson>(i);
                if (combat.HasLearned(lesson))
                {
                    ++completed;
                }
                else if (objective.empty())
                {
                    objective = LevelOneCombat::LessonTitle(lesson);
                }
            }
            if (completed == total)
            {
                heading = "숲의 수호자";
                objective = combat.FarmingObjective();
                completed = combat.BossesDefeated();
                total = LevelOneMap::BossArenaCount;
            }
            direction = combat.bossAwakened
                            ? "수호자 " + std::to_string(combat.BossesDefeated()) + " / " +
                                  std::to_string(LevelOneMap::BossArenaCount)
                            : "각성까지 " + std::to_string(combat.kills) + " / " +
                                  std::to_string(combat.BossKillsRequired());
            if (combat.bossDefeated)
            {
                heading = "끝나지 않는 야생";
                objective = "야생 세대 " + std::to_string(legacy.livingWorld.Generation()) +
                            " · Y 세계 현황";
                direction = RaidStatus(legacy.livingWorld.champion, "배회 지배자");
            }
        }
        Panel(r, x, y, w, 124, Sage());
        Icon(r, glyph, x + 21, y + 24, 12, Sage());
        Text(r, x + 44, y + 29, heading, Paper(), w - 60);
        Pips(r, x + 22, y + 48, completed, total, Sage());
        Text(r, x + 18, y + 77, objective, Paper(), w - 36);
        Text(r, x + 18, y + 101, direction, Muted(), w - 36, .85f);
        Text(r, x + w - 80, y + 118, "O 탐험", Gold(), 70, .75f);
    }

    void DrawQuestTracker(Renderer& r) const
    {
        using namespace GameUi;
        if (menuOpen || showHelp || showJournal || showVillageMap || width < 900 || height < 620)
        {
            return;
        }
        const auto& journal = legacy.rpg.Journal();
        const std::string id = journal.Tracked();
        const auto* definition = Quests::Find(id);
        if (!definition)
        {
            return;
        }
        const float x = width - 314.f, y = 246, w = 294;
        Panel(r, x, y, w, 138, Violet());
        Icon(r, Glyph::Book, x + 22, y + 26, 12, Violet());
        Text(r, x + 44, y + 31, definition->title, Paper(), w - 62);
        const auto next = journal.NextObjective(id);
        const bool active = journal.Phase(id) == Quests::Phase::Active;
        Text(r, x + 18, y + 61,
             active && next < definition->objectives.size() ? journal.ObjectiveText(id, next)
                                                            : journal.Status(id),
             Sage(), w - 36);
        const float fraction = active && next < definition->objectives.size()
                                   ? static_cast<float>(journal.Count(id, next)) /
                                         (std::max)(1u, definition->objectives[next].target)
                               : journal.Phase(id) == Quests::Phase::Ready ||
                                       journal.Phase(id) == Quests::Phase::Completed
                                   ? 1.f
                                   : 0.f;
        Bar(r, x + 20, y + 73, w - 40, 4, fraction, Violet());
        Text(r, x + 18, y + 101, services.QuestDirection(id), Muted(), w - 36, .85f);
        Text(r, x + 18, y + 126, "L  의뢰와 보상 확인", Gold(), w - 36, .85f);
    }

    void DrawInterface(Renderer& r) const
    {
        using namespace GameUi;
        if (menuOpen)
        {
            return;
        }
        if (width < 480 || height < 480)
        {
            Text(r, 12, 28, "창을 480 × 480 이상으로 늘려 주세요.", Paper(), width - 24.f);
            return;
        }
        const auto& combat = legacy.combat;
        const float x = 20, y = 20, w = 304;
        const float hurtFlash = (std::max)(
            combat.HurtFlash(), convoyBattle ? legacy.convoyAmbush.battle.HurtFlash() : 0.f);
        if (hurtFlash > 0)
        {
            const Color flash(1, .2f, .15f, hurtFlash * 1.8f);
            r.Rect(0, 0, static_cast<float>(width), 7, flash);
            r.Rect(0, height - 7.f, static_cast<float>(width), 7, flash);
            r.Rect(0, 7, 7, height - 14.f, flash);
            r.Rect(width - 7.f, 7, 7, height - 14.f, flash);
        }
        const bool alive = !combat.PlayerDead();
        const bool critical = alive && combat.health <= combat.MaxHealth() * .3f;
        const bool tonicReady = alive && legacy.CanSave() && legacy.rpg.Tonics() > 0 &&
                                combat.health < combat.MaxHealth();
        const Color healthTint = tonicFeedback > 0 || restRemaining > 0 ? Sage()
                                 : critical                             ? Danger()
                                                                        : Gold();
        Panel(r, x, y, w, 130, healthTint);
        Ring(r, x + 32, y + 35, 21, Gold(), 12);
        Icon(r, Glyph::Crystal, x + 32, y + 32, 14, Violet());
        Text(r, x + 20, y + 65, std::to_string(combat.level), Paper(), 37, 1.1f);
        std::string district = legacy.journey.StageTwo() ? "봉인된 연금원"
                               : services.InHunting()    ? "잿빛 숲"
                                                         : "마을 사이의 길";
        const int village = VillageSociety::At(services.WorldX(), services.WorldY());
        if (legacy.journey.Away())
        {
            const auto region = legacy.journey.ActiveRegion();
            district =
                "먼 땅  " + std::to_string(region.first) + " : " + std::to_string(region.second);
        }
        if (village >= 0)
        {
            district = VillageSociety::Name(village);
        }
        Text(r, x + 66, y + 26, district, Gold(), w - 158);
        const auto restButton = WorldHudControls::Button(WorldHudControls::Rest, width, height);
        const auto reportButton = WorldHudControls::Button(WorldHudControls::Report, width, height);
        Key(r, restButton.x, restButton.y, "5", restRemaining > 0 ? Sage() : Gold());
        Key(r, reportButton.x, reportButton.y, "6", hasExpeditionSummary ? Sage() : Muted());
        const std::string health = std::to_string(static_cast<int>(combat.health)) + " / " +
                                   std::to_string(static_cast<int>(combat.MaxHealth()));
        Text(r, x + 66, y + 49, "체력  " + health, critical ? Danger() : Paper(), w - 176, .85f);
        const char* recoveryHint = !alive              ? "회복 대기"
                                   : restRemaining > 0 ? "휴식 중"
                                   : tonicFeedback > 0 ? "영약 회복"
                                   : tonicReady        ? "4 영약"
                                   : critical          ? "R 귀환"
                                                       : "";
        Text(r, x + w - 94, y + 49, recoveryHint, healthTint, 78, .78f);
        Bar(r, x + 68, y + 56, w - 86, 11, combat.health / combat.MaxHealth(),
            tonicFeedback > 0 ? Sage() : Color(.66f, .24f, .29f));
        Text(r, x + 66, y + 86,
             "마력  " + std::to_string(static_cast<int>(legacy.skills.Mana())) + " / 100", Muted(),
             w - 82, .85f);
        Bar(r, x + 68, y + 92, w - 86, 5, legacy.skills.Mana() / 100, Color(.41f, .57f, .77f));
        const float xp = combat.level == 50
                             ? 1.f
                             : static_cast<float>(combat.experience) / combat.ExperienceNeeded();
        Bar(r, x + 18, y + 115, w - 36, 3, xp, Gold());
        Text(r, x + 18, y + 103, "Lv", Muted(), 30, .75f);
        Panel(r, x, y + 140, w, 33);
        Chip(r, Glyph::Coin, x + 9, y + 143, 104, std::to_string(legacy.rpg.Coins()));
        Chip(r, Glyph::Herb, x + 112, y + 143, 88, std::to_string(legacy.rpg.Herbs()), Sage());
        const Color tonicTint = tonicReady ? (critical ? Danger() : Sage()) : Muted();
        const auto tonicButton = WorldHudControls::Button(WorldHudControls::Tonic, width, height);
        Icon(r, Glyph::Flask, tonicButton.x + 12, tonicButton.y + 13, 10, tonicTint);
        Text(r, tonicButton.x + 30, tonicButton.y + 19, std::to_string(legacy.rpg.Tonics()),
             tonicTint, 30, .85f);
        Key(r, tonicButton.x + 64, tonicButton.y + 2, "4", tonicTint, 22);

        const auto hotbar = WorldHudControls::Bar(width, height);
        const float slotW = hotbar.slot, hotW = hotbar.w, hotX = hotbar.x, hotY = hotbar.y;
        for (unsigned i = 0; i < static_cast<unsigned>(PlayerSkills::Id::Count); ++i)
        {
            const auto id = static_cast<PlayerSkills::Id>(i);
            const int rank = legacy.skills.Rank(id);
            const bool wardActive =
                id == PlayerSkills::Id::Ward && legacy.skills.WardRemaining() > 0;
            const float cooldown = legacy.skills.Remaining(id);
            const float sx = WorldHudControls::Button(static_cast<int>(i), width, height).x;
            const bool enough = legacy.skills.Mana() >= PlayerSkills::Cost(id);
            const bool available = rank > 0 && cooldown <= 0 && enough && skillCombat &&
                                   !combat.PlayerDead() && legacy.CanSave();
            const Color tint = rank == 0 ? Muted()
                               : i == 0  ? Gold()
                               : i == 1  ? Sage()
                               : i == 3  ? Color(.4f, .86f, 1)
                                         : Violet();
            Panel(r, sx, hotY, slotW, 86, available ? tint : Color(.32f, .29f, .31f));
            Icon(r,
                 i == 0   ? Glyph::Bolt
                 : i == 1 ? Glyph::Shield
                 : i == 2 ? Glyph::Reclaim
                 : i == 3 ? Glyph::Compass
                          : Glyph::Crystal,
                 sx + slotW / 2, hotY + 28, 19, tint);
            if (cooldown > 0)
            {
                const float fraction = (std::min)(1.f, cooldown / PlayerSkills::Cooldown(id));
                r.Rect(sx + 5, hotY + 5, slotW - 10, 45 * fraction, Color(.04f, .03f, .06f, .8f));
                Text(r, sx + slotW / 2 - 10, hotY + 35,
                     std::to_string(static_cast<int>(std::ceil(cooldown))), Paper(), 42, 1.15f);
            }
            Key(r, sx + 5, hotY + 6, PlayerSkills::Key(id), tint,
                id == PlayerSkills::Id::Dash ? 50.f : 24.f);
            Pips(r, sx + slotW / 2 - (PlayerSkills::Basic(id) ? 0 : 13), hotY + 53, rank,
                 PlayerSkills::Basic(id) ? 1 : 3, tint);
            const std::string state =
                rank == 0             ? "미습득"
                : !legacy.CanSave()   ? "잠김"
                : combat.PlayerDead() ? "행동 불가"
                : wardActive          ? "보호 " +
                                   std::to_string(
                                       static_cast<int>(std::ceil(legacy.skills.WardRemaining()))) +
                                   "초"
                : cooldown > 0 ? "재충전"
                : !enough      ? "마력 부족"
                : !skillCombat ? "전투 구역 밖"
                               : "준비";
            Text(r, sx + 9, hotY + 77, state,
                 wardActive && legacy.CanSave() && !combat.PlayerDead() ? Sage()
                 : available                                            ? Paper()
                                                                        : Muted(),
                 slotW - 18, .85f);
        }
        const Color skyTint = atmosphere.daylight < .25f ? Color(.6f, .76f, .94f) : Gold();
        WorldAtmosphere::DrawStatusIcon(r, atmosphere, hotX + 10, hotY - 12, skyTint);
        Text(r, hotX + 23, hotY - 7,
             std::to_string(atmosphere.day) + "일차 " + WorldAtmosphere::Clock(atmosphere) + " · " +
                 WorldAtmosphere::WeatherName(atmosphere) +
                 (detailedAtmosphere ? " · F10 환경" : " · 환경 간소화"),
             skyTint, hotW - 23, .8f);
        if (width >= 1100)
        {
            const char* keys[] = {"I", "K", "L", "O", "C", "B"};
            const Glyph icons[] = {Glyph::Crystal, Glyph::Bolt,  Glyph::Book,
                                   Glyph::Compass, Glyph::Flask, Glyph::Coin};
            for (int i = 0; i < 6; ++i)
            {
                const float sx = 20 + i * 44.f;
                Icon(r, icons[i], sx + 14, height - 67.f, 12, Gold());
                Key(r, sx + 2, height - 49.f, keys[i]);
            }
        }
        Text(r, width - 270.f, height - 17.f, "Y 세계 · P 토벌 · H 조작 · F9 정보", Muted(), 260,
             .8f);
        std::string hint = noticeTimer > 0 ? notice : "";
        if (hint.empty())
        {
            const int rune = services.NearRuinsRune();
            hint = npcGuide.inTalkRange && !services.NearPortal()
                       ? "E  " + npcGuide.title + "와 대화 · 추적 인물 우선"
                   : rune >= 0 ? (legacy.rpg.Journal().RuinsAttuned(static_cast<unsigned>(rune))
                                      ? "이 문양에는 복원의 불씨가 남아 있습니다."
                                      : "E  연금원의 문양 확인·안정화  /  L 복원 의뢰")
                   : services.NearPortal()
                       ? (legacy.journey.StageTwo() ? "E  마을로 귀환"
                                                    : "E  봉인된 연금원으로 · 권장 Lv.6~10")
                   : services.NearCamp()         ? "E  신호대와 방문객 · 5 정착 거점 휴식"
                   : services.ShopVillage() >= 0 ? "E / B  교역소  ·  L 의뢰  ·  C 연금술"
                   : services.NearAlchemyBench() ? "E / C  연금술 작업대"
                   : services.NearQuestContact() ? "E  에린과 대화  ·  L 치료 의뢰"
                   : !services.InHunting() &&
                           VillageSociety::At(services.WorldX(), services.WorldY()) >= 0 &&
                           combat.health < combat.MaxHealth()
                       ? "5  마을 휴식 · 4 영약 빠른 사용"
                       : "";
        }
        if (nearbyResident && nearbyResident->valid && !showHelp && !showLivingWorld &&
            !showJournal && !showDiagnostics)
        {
            const auto button = WorldHudControls::Button(WorldHudControls::Talk, width, height);
            const bool compact = height < 620;
            Panel(r, button.x, button.y, button.w, compact ? 60.f : 80.f, Sage());
            r.Rect(button.x + 2, button.y + 2, button.w - 4, button.h - 2, Color(.13f, .22f, .19f));
            Icon(r, Glyph::Talk, button.x + 18, button.y + 18, 10, Sage());
            Text(r, button.x + 36, button.y + 22, nearbyResident->name + " · 클릭 대화", Paper(),
                 button.w - 48, .9f);
            const auto& detail = hint.empty() ? nearbyResident->activity : hint;
            if (compact)
            {
                Text(r, button.x + 16, button.y + 48, detail, Muted(), button.w - 32, .78f);
            }
            else
            {
                const auto lines = Wrap(r, detail, button.w - 32);
                for (std::size_t i = 0; i < (std::min)(std::size_t(2), lines.size()); ++i)
                {
                    Text(r, button.x + 16, button.y + 48 + i * 20, lines[i], Muted(), button.w - 32,
                         .85f);
                }
            }
        }
        else if (nearbyResource && nearbyResource->valid && !showHelp && !showLivingWorld &&
                 !showJournal && !showDiagnostics)
        {
            const auto button = WorldHudControls::Button(WorldHudControls::Harvest, width, height);
            const bool compact = height < 620;
            const auto tint = nearbyResource->growing ? Muted()
                              : nearbyResource->herb  ? Sage()
                                                      : Violet();
            Panel(r, button.x, button.y, button.w, compact ? 60.f : 80.f, tint);
            r.Rect(button.x + 2, button.y + 2, button.w - 4, button.h - 2, Color(.13f, .19f, .19f));
            Icon(r, nearbyResource->herb ? Glyph::Herb : Glyph::Crystal, button.x + 18,
                 button.y + 18, 10, tint);
            Text(r, button.x + 36, button.y + 22,
                 std::string(nearbyResource->herb ? "약초" : "정수") +
                     (nearbyResource->growing ? " · " + std::to_string(nearbyResource->remaining) +
                                                    "초 뒤 재생 · 클릭 확인"
                                              : " · 클릭 채집"),
                 Paper(), button.w - 48, .9f);
            const std::string detail =
                !hint.empty() ? hint
                : nearbyResource->growing
                    ? "재생까지 " + std::to_string(nearbyResource->remaining) + "초"
                    : "재료 1개 · I 소지품 / C 제작";
            const auto lines = Wrap(r, detail, button.w - 32);
            const auto count = (std::min)(compact ? std::size_t(1) : std::size_t(2), lines.size());
            for (std::size_t i = 0; i < count; ++i)
            {
                Text(r, button.x + 16, button.y + 48 + i * 20, lines[i], Muted(), button.w - 32,
                     .8f);
            }
        }
        else if (!hint.empty())
        {
            const float toastW = (std::min)(660.f, width - 40.f);
            const auto lines = Wrap(r, hint, toastW - 48);
            const auto count = (std::min)(std::size_t(2), lines.size());
            const float toastH = 20.f + count * 20.f, tx = (width - toastW) / 2,
                        ty = hotY - toastH - 26;
            Panel(r, tx, ty, toastW, toastH, Sage());
            Icon(r, Glyph::Talk, tx + 18, ty + 20, 10, Sage());
            for (std::size_t i = 0; i < count; ++i)
            {
                Text(r, tx + 36, ty + 24 + i * 20, lines[i], Paper(), toastW - 48);
            }
        }
        if (showJournal)
        {
            const float dw = 308;
            const float dx = width >= 850 ? width - 328.f : (width - dw) / 2;
            const float dy = width >= 850 ? (height >= 700 ? 244.f : 20.f) : (height - 234.f) / 2;
            Panel(r, dx, dy, dw, 234, Sage());
            if (selectedResident >= 0 &&
                selectedResident < static_cast<int>(legacy.society.residents.size()))
            {
                const auto& resident = legacy.society.residents[selectedResident];
                Ring(r, dx + 38, dy + 43, 25, Gold(), 12);
                r.Ellipse(dx + 38, dy + 35, 8, 10, Muted());
                r.Triangle({dx + 22, dy + 59}, {dx + 38, dy + 43}, {dx + 54, dy + 59}, Muted());
                Text(r, dx + 78, dy + 35, VillageSociety::ResidentName(resident), Paper(), dw - 96,
                     1.1f);
                Text(r, dx + 78, dy + 58,
                     resident.courier ? "우편 배달부"
                                      : VillageSociety::Personality(resident.personality),
                     Gold(), dw - 96);
                const int relation = legacy.relationships.Score(resident, legacy.rpg);
                Text(r, dx + 18, dy + 92,
                     std::string(NpcRelationships::Label(relation)) + "  " +
                         std::to_string(relation),
                     Sage(), dw - 36);
                Text(r, dx + 18, dy + 118, legacy.society.ActivityLabel(resident), Paper(),
                     dw - 36);
                Text(r, dx + 18, dy + 144,
                     std::string(VillageSociety::Name(resident.village)) + "  " +
                         std::to_string(resident.lot + 1) + "번 집",
                     Muted(), dw - 36);
                Text(r, dx + 18, dy + 168,
                     "소식을 아는 마을  " +
                         std::to_string(VillageSociety::KnownVillages(resident)) + " / 7",
                     Muted(), dw - 36);
                const auto home = VillageSociety::House(resident.village, resident.lot);
                Text(r, dx + 18, dy + 192,
                     resident.courier ? legacy.economy.CargoDescription(resident.id)
                     : resident.destination >= 0
                         ? std::string("가는 곳  ") + VillageSociety::Name(resident.destination)
                         : "집 앞 (" + std::to_string(static_cast<int>(home.x)) + "," +
                               std::to_string(static_cast<int>(home.y)) + ") · E 대화",
                     Muted(), dw - 36);
                Text(r, dx + 18, dy + 221, "J 접기  ·  가까이 다가가 E 대화", Gold(), dw - 36,
                     .85f);
            }
            else
            {
                Icon(r, Glyph::Talk, dx + dw / 2, dy + 64, 30, Sage());
                Text(r, dx + 24, dy + 122, "아직 만난 주민이 없습니다.", Paper(), dw - 48);
                Text(r, dx + 24, dy + 154, "가까운 주민에게 E로 말을 걸어 보세요.", Muted(),
                     dw - 48);
                Text(r, dx + 24, dy + 216, "J  접기", Gold(), dw - 48);
            }
        }
        if (showDiagnostics && !showHelp && !(showJournal && width < 850))
        {
            const float dx = 20, dy = height >= 760 ? 334.f : 194.f, dw = 304;
            Panel(r, dx, dy, dw, 164, Muted());
            Text(r, dx + 16, dy + 25, fpsLabel + "  /  F9 닫기", Sage(), dw - 32);
            Text(r, dx + 16, dy + 48,
                 "청크 " + std::to_string(chunkX) + "," + std::to_string(chunkY) + "  /  로딩 " +
                     std::to_string(loadedChunks),
                 Muted(), dw - 32);
            Text(r, dx + 16, dy + 71,
                 "공격 " + std::to_string(static_cast<int>(combat.Damage())) + "  /  무기 +" +
                     std::to_string(combat.weaponRank),
                 Paper(), dw - 32);
            Text(r, dx + 16, dy + 94,
                 "사거리 " + std::to_string(combat.AttackRange()).substr(0, 4) + "  /  습득 " +
                     std::to_string(combat.MagnetRadius()).substr(0, 4),
                 Muted(), dw - 32);
            const auto& fx = r.Effects().settings;
            Text(r, dx + 16, dy + 117,
                 std::string("후처리 ") +
                     (r.Effects().IsReady() ? (fx.enabled ? "켜짐" : "꺼짐") : "사용 불가") +
                     "  /  F1~8 효과",
                 Muted(), dw - 32);
            Text(r, dx + 16, dy + 141, legacy.saveStatus, Sage(), dw - 32, .85f);
        }
        if (showHelp)
        {
            r.Rect(0, 0, static_cast<float>(width), static_cast<float>(height),
                   Color(.025f, .02f, .04f, .85f));
            const float hw = (std::min)(720.f, width - 40.f), hh = 458, hx = (width - hw) / 2,
                        hy = (height - hh) / 2;
            Panel(r, hx, hy, hw, hh, Gold());
            Icon(r, Glyph::Compass, hx + 32, hy + 34, 18, Gold());
            Text(r, hx + 66, hy + 40, "여행자의 길잡이", Paper(), hw - 90, 1.3f);
            const char* instructions[] = {
                "W A S D  이동   /   Shift 달리기   /   + - 확대·축소",
                "자동 공격·습득 / 4 영약 / Z 공명탄 X 보호막 V 생명 환원",
                "Space 잔향 도약   /   F 공명 파열   /   보스 예고 뒤 반격",
                "E 주변 상호작용 / 주민·자원 이름 클릭: 대화·채집 / 신호대·포털",
                "I 소지품·장비·성장   /   K 주술 습득·강화",
                "L 의뢰·보상   /   O 탐험·이동 / Tab 지도   /   P 토벌",
                "C 연금술 / B 교역소 / T 순찰 대화·의뢰 / Y 세계·사회 관측",
                "J 주민 정보 / L 인물 추적 / Backspace 해제 / M 경로 / N 지도",
                "R 귀환 / 5 거점 휴식 / Q 사거리 / U 보급 해제 / 1·2·3 감정",
                "6 최근 귀환 요약 / 메뉴: ↑↓ 선택 / ←→ 항목·수량 / Enter 실행",
                "마우스: 스킬·영약·5·6 클릭 / 메뉴 재클릭·휠 / 우클릭 취소",
                "PgUp·PgDn 상세 설명   /   Esc 메뉴 닫기·일시정지",
                "F9 정보   /   F10 환경 연출   /   F1~8 효과   /   G 격자"};
            for (int i = 0; i < 13; ++i)
            {
                Text(r, hx + 24, hy + 86 + i * 26, instructions[i], i % 2 ? Muted() : Paper(),
                     hw - 48, hw < 600 ? .85f : 1.f);
            }
            Text(r, hx + 24, hy + 442, "H 또는 Esc  길잡이 접기", Gold(), hw - 48);
        }
    }

    Color BossArenaColor(int index) const
    {
        return BossArenaColor(legacy, index);
    }

    const WorldServices services;
    const LegacyState& legacy;
};
