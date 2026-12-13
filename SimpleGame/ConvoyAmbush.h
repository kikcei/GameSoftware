#pragma once

#include "ConvoyRoadEvents.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <istream>
#include <ostream>
#include <set>
#include <string>
#include <utility>

// A compact road encounter owns its opponents. Journey combat and cargo never own copies.
class ConvoyAmbush
{
public:

    struct Route
    {
        unsigned defended = 0, outcome = 0;
        double safeUntil = 0;
    };

    struct CargoImpact
    {
        int slot = -1;
        unsigned trip = 0;
    };

    CargoImpact TakeCargoImpact()
    {
        const auto result = cargoImpact;
        cargoImpact = {};
        return result;
    }

    std::array<Route, 6> routes{};
    LevelOneCombat battle;
    int slot = -1;
    unsigned trip = 0;
    double remaining = 0, warning = 0;
    float guardFraction = 1, guardCooldown = 0;
    bool playerCredit = false;

    bool Active() const
    {
        return slot >= 0;
    }

    VillageSociety::Position Origin() const
    {
        const auto site = ConvoyRoadEvents::Site(slot);
        const int road = ConvoyRoadEvents::RoadIndex(slot);
        // Post offices are east of town centers. Their midpoint is not the safe gap midpoint.
        // Keep the whole 40-tile combat strip at least one tile outside both town boundaries.
        const double left = VillageSociety::Center(road).x + VillageSociety::HalfSize + 21,
                     right = VillageSociety::Center(road + 1).x - VillageSociety::HalfSize - 21;
        const double center = (std::max)(left, (std::min)(right, site.x));
        return {center - 40, VillageSociety::StreetY - 40.0};
    }

    bool Contains(double px, double py, bool indoor, const LevelOneMap& map) const
    {
        if (!Active() || indoor)
        {
            return false;
        }
        const auto origin = Origin();
        return map.CombatArea(px - origin.x, py - origin.y);
    }

    int HeldCourier() const
    {
        return Active() ? static_cast<int>(VillageEconomy::CourierId(slot)) : -1;
    }

    bool Matches(const PatrolContracts& contracts, const VillageEconomy& economy,
                 const VillageSociety& society) const
    {
        return Active() && ConvoyRoadEvents::RoadIndex(slot) >= 0 &&
               contracts.escort.duty == PatrolContracts::Duty::Outbound &&
               contracts.escort.slot == slot && contracts.escort.trip == trip &&
               contracts.Validate(economy, society);
    }

    void Reconcile(double now, const PatrolContracts& contracts, const VillageEconomy& economy,
                   const VillageSociety& society)
    {
        if (Active() && !Matches(contracts, economy, society))
        {
            Finish(now, 2);
        }
    }

    void UpdateWorld(double dt, double now, const PatrolContracts& contracts,
                     const ConvoyRoadEvents& roads, const VillageEconomy& economy,
                     const VillageSociety& society, const LivingWorld& world,
                     const LevelOneCombat& player, double px, double py, bool present)
    {
        if (!std::isfinite(dt) || dt <= 0 || !std::isfinite(now) || now < 0)
        {
            return;
        }
        dt = (std::min)(.5, dt);
        Reconcile(now, contracts, economy, society);
        if (Active())
        {
            remaining = (std::max)(0.0, remaining - dt);
            warning = (std::max)(0.0, warning - dt);
            if (remaining <= 0)
            {
                Finish(now, 2);
            }
            return;
        }
        const auto& escort = contracts.escort;
        const int road = ConvoyRoadEvents::RoadIndex(escort.slot);
        if (!present || roads.Active() || escort.duty != PatrolContracts::Duty::Outbound ||
            road < 0 || (seenSlot == escort.slot && seenTrip == escort.trip) ||
            !contracts.Validate(economy, society))
        {
            return;
        }
        const auto* carrier = society.FindResident(VillageEconomy::CourierId(escort.slot));
        if (!carrier)
        {
            return;
        }
        const auto site = ConvoyRoadEvents::Site(escort.slot);
        const double middle = PatrolContracts::RoadProgress(escort.slot, site),
                     progress = PatrolContracts::RoadProgress(escort.slot, carrier->position);
        const auto guard = PatrolContracts::RoadPosition(escort.slot, escort.distance);
        if (progress < middle + 4 || progress > middle + 8 ||
            std::hypot(px - carrier->position.x, py - carrier->position.y) > 8 ||
            std::hypot(guard.x - carrier->position.x, guard.y - carrier->position.y) > 5)
        {
            return;
        }
        seenSlot = escort.slot;
        seenTrip = escort.trip;
        dirty = true;
        if (now < routes[road].safeUntil)
        {
            notice = "지난 방어 기록을 본 습격자들이 물러났습니다. 보급 호송은 계속됩니다.";
            return;
        }
        slot = escort.slot;
        trip = escort.trip;
        remaining = 90;
        warning = 2;
        guardFraction = 1;
        guardCooldown = 0;
        playerCredit = false;
        impactEmitted = false;
        battle.BeginRoadEncounter();
        const auto& hunter = world.hunters[escort.village];
        const float hp = (std::max)(
            60.f, (std::min)(10000000.f, (std::max)(player.Damage(), hunter.Damage()) * 2.6f));
        const float strength = (std::max)(
            .8f, (std::min)(25.f, (std::max)(player.MaxHealth(), hunter.MaxHealth()) / 180.f));
        const double direction = VillageEconomy::CargoDestination(slot) > escort.village ? 1 : -1;
        const auto origin = Origin();
        for (unsigned i = 0; i < 3; ++i)
        {
            LevelOneCombat::Enemy enemy;
            enemy.id = i + 1;
            enemy.x = enemy.aimX = carrier->position.x - origin.x + direction * (1.4 + i * .8);
            enemy.y = enemy.aimY = 40 + (static_cast<int>(i) - 1) * .55;
            enemy.health = enemy.maxHealth = hp;
            enemy.strength = strength;
            enemy.evolved = true;
            enemy.attackCooldown = .8f;
            battle.enemies.push_back(enemy);
        }
        notice = "길목에 습격자 셋! 배달부가 대기합니다. 자동 공격과 Z/X/V/Space/F로 순찰대와 "
                 "방어하세요.";
    }

    void SyncPlayer(const LevelOneCombat& player, const PlayerSkills& skills)
    {
        battle.CopyProgressFrom(player);
        battle.ConfigureSkills(skills);
    }

    // Called after a skill too, so a last hit is resolved before its save snapshot is captured.
    void Resolve(double now, LevelOneCombat& player, LivingWorld& world,
                 const PatrolContracts& contracts, double px, double py, bool present)
    {
        if (!Active())
        {
            return;
        }
        player.health = battle.health;
        for (const auto& defeat : battle.TakeEcologyDefeats())
        {
            playerCredit = playerCredit || defeat.playerCredit;
            if (defeat.hunter == contracts.escort.village)
            {
                world.RecordHunterKill(static_cast<unsigned>(defeat.hunter));
            }
            dirty = true;
        }
        // Presentation-only corpses do not become permanent rewards or saved enemies.
        battle.TakeVisualDefeats();
        if (battle.enemies.empty())
        {
            const auto origin = Origin();
            const bool together = present && !player.PlayerDead() && px - origin.x >= 20 &&
                                  px - origin.x <= 60 && py - origin.y >= 38.5 &&
                                  py - origin.y <= 41.5;
            Finish(now, player.PlayerDead() ? 2u : playerCredit && together ? 1u : 3u);
        }
    }

    void UpdateBattle(float dt, double now, LevelOneCombat& player, PlayerSkills& skills,
                      LivingWorld& world, PatrolContracts& contracts, const LevelOneMap& map,
                      double px, double py, bool indoor)
    {
        if (dt <= 0)
        {
            return;
        }
        if (!Contains(px, py, indoor, map))
        {
            battle.SuspendRoadEncounter();
            return;
        }
        SyncPlayer(player, skills);
        if (warning > 0)
        {
            return;
        }
        const auto origin = Origin();
        const float oldHealth = battle.health, oldGuard = guardFraction;
        battle.Update(dt, px - origin.x, py - origin.y, map, nullptr, &skills);
        guardCooldown = (std::max)(0.f, guardCooldown - dt);
        const auto guard = PatrolContracts::RoadPosition(slot, contracts.escort.distance);
        const auto& hunter = world.hunters[contracts.escort.village];
        if (!player.PlayerDead() && !battle.PlayerDead() && guardCooldown <= 0)
        {
            unsigned target = 0;
            double closest = 1.6;
            for (const auto& enemy : battle.enemies)
            {
                const double distance =
                    std::hypot(enemy.x + origin.x - guard.x, enemy.y + origin.y - guard.y);
                if (distance < closest)
                {
                    closest = distance;
                    target = enemy.id;
                }
            }
            if (target)
            {
                const float counter =
                    battle.NpcStrike(target, contracts.escort.village, hunter.Damage(),
                                     guard.x - origin.x, guard.y - origin.y);
                guardFraction = (std::max)(0.f, guardFraction - counter / hunter.MaxHealth());
                guardCooldown = 1.2f;
                dirty = true;
            }
        }
        const bool nearbyHit =
            battle.health < oldHealth && std::hypot(px - guard.x, py - guard.y) <= 4;
        if (!impactEmitted && (nearbyHit || guardFraction < oldGuard))
        {
            cargoImpact = {slot, trip};
            impactEmitted = true;
            dirty = true;
        }
        Resolve(now, player, world, contracts, px, py, true);
        if (Active() && (guardFraction <= 0 || player.PlayerDead()))
        {
            if (guardFraction <= 0)
            {
                contracts.Recall(contracts.escort.village);
            }
            Finish(now, 2);
        }
    }

    PatrolContracts::Guide MakeGuide(double px, double py, bool indoor) const
    {
        PatrolContracts::Guide guide;
        if (!Active() || indoor)
        {
            return guide;
        }
        const auto origin = Origin();
        guide.active = true;
        guide.x = origin.x + battle.enemies.front().x;
        guide.y = origin.y + battle.enemies.front().y;
        guide.title = warning > 0 ? "물자길 습격 · 전투 준비" : "순찰대와 보급 호송 방어";
        guide.task = "남은 습격자 " + std::to_string(battle.enemies.size()) + "/3 · 운송대 대기 " +
                     std::to_string(static_cast<int>(std::ceil(remaining))) + "초";
        guide.direction =
            "순찰대 체력 " + std::to_string(static_cast<int>(std::ceil(guardFraction * 100))) +
            "% · 현장까지 " +
            std::to_string(
                static_cast<long long>(std::ceil(std::hypot(guide.x - px, guide.y - py)))) +
            "타일";
        return guide;
    }

    std::string Describe(int village, double now) const
    {
        std::string result;
        for (unsigned i = 0; i < routes.size(); ++i)
        {
            if (static_cast<int>(i) != village && static_cast<int>(i + 1) != village)
            {
                continue;
            }
            const auto& route = routes[i];
            result += "\n물자길 " + std::string(VillageSociety::Name(i)) + " ↔ " +
                      VillageSociety::Name(i + 1) + " · 함께 방어 " +
                      std::to_string(route.defended) + "회.";
            if (Active() && ConvoyRoadEvents::RoadIndex(slot) == static_cast<int>(i))
            {
                result += " 습격자 " + std::to_string(battle.enemies.size()) + "명과 교전 중.";
            }
            else if (route.outcome)
            {
                result += route.outcome == 1   ? " 지난 공동 방어를 기억합니다."
                          : route.outcome == 3 ? " 순찰대가 습격자를 물리쳤습니다."
                                               : " 운송대가 습격을 피해 길을 이어갔습니다.";
                if (now < route.safeUntil)
                {
                    result += " 아직 습격자들이 다시 모이지 못했습니다.";
                }
            }
        }
        return result;
    }

    bool TakeDirty()
    {
        const bool result = battle.TakeDirty() || dirty;
        dirty = false;
        return result;
    }

    std::string TakeNotice()
    {
        std::string result;
        result.swap(notice);
        return result;
    }

    void Write(std::ostream& out) const
    {
        out << "CONVOY_AMBUSH_V2 " << seenSlot << ' ' << seenTrip << '\n';
        for (const auto& route : routes)
        {
            out << route.defended << ' ' << route.outcome << ' ' << route.safeUntil << '\n';
        }
        out << slot << ' ' << trip << ' ' << remaining << ' ' << warning << ' ' << guardFraction
            << ' ' << guardCooldown << ' ' << playerCredit << ' ' << impactEmitted << ' '
            << (Active() ? battle.enemies.size() : 0) << '\n';
        if (Active())
        {
            for (const auto& enemy : battle.enemies)
            {
                out << enemy.id << ' ' << enemy.x << ' ' << enemy.y << ' ' << enemy.health << ' '
                    << enemy.maxHealth << ' ' << enemy.strength << ' ' << enemy.playerHit << ' '
                    << enemy.lastHunter << '\n';
            }
        }
    }

    bool Read(std::istream& in)
    {
        ConvoyAmbush loaded;
        std::string marker;
        if (!(in >> marker >> loaded.seenSlot >> loaded.seenTrip) ||
            (marker != "CONVOY_AMBUSH_V1" && marker != "CONVOY_AMBUSH_V2") ||
            loaded.seenTrip > 1000000000u ||
            (loaded.seenSlot == -1
                 ? loaded.seenTrip != 0
                 : ConvoyRoadEvents::RoadIndex(loaded.seenSlot) < 0 || loaded.seenTrip == 0))
        {
            return false;
        }
        for (auto& route : loaded.routes)
        {
            if (!(in >> route.defended >> route.outcome >> route.safeUntil) ||
                route.defended > 1000000000u || route.outcome > 3 ||
                !std::isfinite(route.safeUntil) || route.safeUntil < 0 ||
                (route.outcome == 0 && (route.defended || route.safeUntil)) ||
                (route.outcome == 1 && !route.defended))
            {
                return false;
            }
        }
        const bool recovery = marker == "CONVOY_AMBUSH_V2";
        unsigned count = 0;
        if (!(in >> loaded.slot >> loaded.trip >> loaded.remaining >> loaded.warning >>
              loaded.guardFraction >> loaded.guardCooldown >> loaded.playerCredit) ||
            (recovery && !(in >> loaded.impactEmitted)) || !(in >> count) ||
            !std::isfinite(loaded.remaining) || !std::isfinite(loaded.warning) ||
            !std::isfinite(loaded.guardFraction) || !std::isfinite(loaded.guardCooldown) ||
            loaded.guardFraction <= 0 || loaded.guardFraction > 1 || loaded.guardCooldown < 0 ||
            loaded.guardCooldown > 1.2f ||
            (loaded.slot == -1
                 ? loaded.trip || loaded.remaining || loaded.warning || loaded.guardFraction != 1 ||
                       loaded.guardCooldown || loaded.playerCredit || loaded.impactEmitted || count
                 : ConvoyRoadEvents::RoadIndex(loaded.slot) < 0 || loaded.slot != loaded.seenSlot ||
                       loaded.trip != loaded.seenTrip || loaded.remaining <= 0 ||
                       loaded.remaining > 90 || loaded.warning < 0 || loaded.warning > 2 ||
                       loaded.warning > loaded.remaining || count == 0 || count > 3))
        {
            return false;
        }
        if (loaded.Active())
        {
            // Existing V1 encounters keep their original cargo intact during migration.
            loaded.impactEmitted = loaded.impactEmitted || !recovery;
            loaded.battle.BeginRoadEncounter();
        }
        std::set<unsigned> ids;
        for (unsigned i = 0; i < count; ++i)
        {
            LevelOneCombat::Enemy enemy;
            if (!(in >> enemy.id >> enemy.x >> enemy.y >> enemy.health >> enemy.maxHealth >>
                  enemy.strength >> enemy.playerHit >> enemy.lastHunter) ||
                enemy.id < 1 || enemy.id > 3 || !ids.insert(enemy.id).second ||
                !std::isfinite(enemy.x) || !std::isfinite(enemy.y) || enemy.x < 20 ||
                enemy.x > 60 || enemy.y < 38.5 || enemy.y > 41.5 || !std::isfinite(enemy.health) ||
                !std::isfinite(enemy.maxHealth) || enemy.health < .001f ||
                enemy.health > enemy.maxHealth || enemy.maxHealth < 60 ||
                enemy.maxHealth > 10000000.f || !std::isfinite(enemy.strength) ||
                enemy.strength < .8f || enemy.strength > 25 || enemy.lastHunter < -1 ||
                enemy.lastHunter > 6)
            {
                return false;
            }
            enemy.aimX = enemy.x;
            enemy.aimY = enemy.y;
            enemy.attackCooldown = .8f;
            enemy.evolved = true;
            loaded.battle.enemies.push_back(enemy);
        }
        *this = std::move(loaded);
        return true;
    }

    bool Validate(const PatrolContracts& contracts, const ConvoyRoadEvents& roads,
                  const VillageEconomy& economy, const VillageSociety& society) const
    {
        if (!Active())
        {
            return true;
        }
        if (roads.Active() || !Matches(contracts, economy, society))
        {
            return false;
        }
        for (const auto& enemy : battle.enemies)
        {
            if (enemy.lastHunter >= 0 && enemy.lastHunter != contracts.escort.village)
            {
                return false;
            }
        }
        return true;
    }

private:

    int seenSlot = -1;
    unsigned seenTrip = 0;
    bool dirty = false;
    bool impactEmitted = false;
    CargoImpact cargoImpact;
    std::string notice;

    void Finish(double now, unsigned outcome)
    {
        auto& route = routes[ConvoyRoadEvents::RoadIndex(slot)];
        if (outcome == 1)
        {
            route.defended = (std::min)(1000000000u, route.defended + 1);
        }
        route.outcome = outcome;
        route.safeUntil = now + (outcome == 2 ? 180 : 900);
        slot = -1;
        trip = 0;
        remaining = warning = 0;
        guardFraction = 1;
        guardCooldown = 0;
        playerCredit = false;
        impactEmitted = false;
        battle.enemies.clear();
        battle.projectiles.clear();
        dirty = true;
        notice = outcome == 1 ? "호송 방어 성공! 화물 확인 후 배송을 이어갑니다. 이 길은 15분간 "
                                "습격자들이 접근하지 못합니다."
                 : outcome == 3
                     ? "순찰대가 습격을 막았습니다. 남은 화물을 확인하고 길을 이어갑니다."
                     : "운송대가 습격을 벗어났습니다. 남은 화물을 확인하고 길을 이어갑니다.";
    }
};
