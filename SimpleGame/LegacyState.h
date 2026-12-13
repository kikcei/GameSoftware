#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <iterator>
#include <set>
#include <string>
#include <tuple>
#include <vector>
#include "LevelOneCombat.h"
#include "VillageSociety.h"
#include "ModelAppearance.h"
#include <map>
#include <memory>
#include <sstream>
#include <stdexcept>
#include "SaveWriter.h"
#include "HuntingJourney.h"
#include "RenderDiagnostics.h"
#include "NpcRelationships.h"
#include "VillageEconomy.h"
#include "ResourceRegrowth.h"
#include "LivingWorld.h"
#include "PatrolContracts.h"
#include "ConvoyRoadEvents.h"
#include "ConvoyAmbush.h"
#include "CargoRecovery.h"

// Chunk-relative position used by world saves.
struct WorldPosition
{
    std::int64_t cx = 0, cy = 0;
    double x = 8, y = 11;
};

class LegacyState
{
    static constexpr int CurrentVersion = 28;
    std::wstring path;
    bool writable = false;
    bool needsBackup = false;
    HANDLE lock = INVALID_HANDLE_VALUE;
    std::unique_ptr<SaveWriter> writer;
    std::uint64_t reportedAttempt = 0;

    static int Version(const std::string& marker)
    {
        for (int version = 1; version <= CurrentVersion; ++version)
        {
            if (marker == "LEGACY_V" + std::to_string(version))
            {
                return version;
            }
        }
        return 0;
    }

    static bool Valid(const WorldPosition& p)
    {
        const std::int64_t bound = 1000000000000LL;

        return p.cx >= -bound && p.cx <= bound && p.cy >= -bound && p.cy <= bound &&
               std::isfinite(p.x) && std::isfinite(p.y) && p.x >= 0 && p.x < 16 && p.y >= 0 &&
               p.y < 16;
    }

    static bool ReadPosition(std::istream& in, WorldPosition& p)
    {
        return static_cast<bool>(in >> p.cx >> p.cy >> p.x >> p.y) && Valid(p);
    }

    static void WritePosition(std::ostream& out, const WorldPosition& p)
    {
        out << p.cx << ' ' << p.cy << ' ' << p.x << ' ' << p.y << '\n';
    }

    // Read retired V1–V4 records only to migrate the rest of an existing save.
    static bool ReadRetiredLife(std::istream& in, int& mood, std::size_t& count)
    {
        double seconds, distance, running, moving;
        unsigned gathered;
        if (!(in >> seconds >> distance >> running >> moving >> gathered >> mood >> count) ||
            !std::isfinite(seconds) || !std::isfinite(distance) || !std::isfinite(running) ||
            !std::isfinite(moving) || seconds < 0 || distance < 0 || running < 0 || moving < 0 ||
            running > moving + .01 || moving > seconds + .01 || mood < 0 || mood > 2 || count > 65)
        {
            return false;
        }
        for (std::size_t i = 0; i < count; ++i)
        {
            WorldPosition point;
            if (!ReadPosition(in, point))
            {
                return false;
            }
        }
        return true;
    }

public:

    using Harvest = ResourceRegrowth::Key;
    WorldPosition player;
    int mood = 0;
    std::set<Harvest> harvested;
    ResourceRegrowth regrowth;
    std::string saveStatus = "저장 준비 전";
    LevelOneCombat combat;
    HuntingJourney journey;
    RpgProgress rpg;
    PlayerSkills skills;
    NpcRelationships relationships;
    VillageSociety society;
    VillageEconomy economy;
    LivingWorld livingWorld;
    PatrolContracts patrolContracts;
    ConvoyRoadEvents roadEvents;
    ConvoyAmbush convoyAmbush;
    CargoRecovery cargoRecovery;
    std::map<std::string, Models::Appearance> appearances;

    ~LegacyState()
    {
        writer.reset();
        if (lock != INVALID_HANDLE_VALUE)
        {
            CloseHandle(lock);
        }
    }

    static const char* MoodLabel(int mood)
    {
        return mood == 1 ? "슬픔" : (mood == 2 ? "결의" : "평온");
    }

    bool CanSave() const
    {
        return writable;
    }

    void Open()
    {
        wchar_t executable[32768] = {};
        DWORD length = GetModuleFileNameW(nullptr, executable, 32768);

        if (!length || length >= 32768)
        {
            saveStatus = "저장 오류: 실행 파일 경로 확인 필요";

            return;
        }

        std::wstring folder(executable, length);
        folder = folder.substr(0, folder.find_last_of(L"\\/")) + L"\\Saves";

        if (!CreateDirectoryW(folder.c_str(), nullptr) && GetLastError() != ERROR_ALREADY_EXISTS)
        {
            saveStatus = "저장 오류: 폴더에 쓸 수 없음";

            return;
        }

        path = folder + L"\\legacy-v1.txt";
        lock = CreateFileW((folder + L"\\legacy.lock").c_str(), GENERIC_READ | GENERIC_WRITE, 0,
                           nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);

        if (lock == INVALID_HANDLE_VALUE)
        {
            saveStatus = "저장 잠김: 다른 게임 창을 닫아 주세요";

            return;
        }

        DWORD attr = GetFileAttributesW(path.c_str());

        if (attr == INVALID_FILE_ATTRIBUTES)
        {
            if (GetLastError() != ERROR_FILE_NOT_FOUND)
            {
                saveStatus = "저장 오류: 파일을 확인할 수 없음";

                return;
            }

            writable = true;
            saveStatus = "새로운 세계 / 자동 저장 켜짐";

            return;
        }

        std::ifstream in(path.c_str());
        WorldPosition loadedPlayer;
        int loadedMood = 0;
        std::size_t retiredCount = 0;
        std::set<Harvest> loadedHarvest;
        ResourceRegrowth loadedRegrowth;
        LevelOneCombat loadedCombat;
        HuntingJourney loadedJourney;
        RpgProgress loadedRpg;
        PlayerSkills loadedSkills;
        NpcRelationships loadedRelationships;
        VillageSociety loadedSociety;
        VillageEconomy loadedEconomy;
        LivingWorld loadedLivingWorld;
        PatrolContracts loadedPatrolContracts;
        ConvoyRoadEvents loadedRoadEvents;
        ConvoyAmbush loadedConvoyAmbush;
        CargoRecovery loadedCargoRecovery;
        std::map<std::string, Models::Appearance> loadedAppearances;
        std::string magic;
        unsigned seed = 0;
        std::size_t count = 0;
        bool ok = static_cast<bool>(in >> magic >> seed);
        const int version = Version(magic);
        ok = ok && version != 0 && seed == 20260908 && ReadPosition(in, loadedPlayer);

        if (ok && version >= 5)
        {
            ok = static_cast<bool>(in >> loadedMood) && loadedMood >= 0 && loadedMood <= 2;
        }
        else if (ok)
        {
            std::size_t trailCount = 0;
            ok = ReadRetiredLife(in, loadedMood, trailCount) &&
                 static_cast<bool>(in >> retiredCount) && retiredCount <= 100000;
            for (std::size_t i = 0; ok && i < retiredCount; ++i)
            {
                WorldPosition position;
                int oldMood = 0, direction = 0;
                std::size_t waypoint = 0;
                ok = ReadPosition(in, position) && ReadRetiredLife(in, oldMood, trailCount) &&
                     static_cast<bool>(in >> waypoint >> direction) && waypoint < trailCount &&
                     (direction == -1 || direction == 1);
            }
        }

        if (ok)
        {
            ok = static_cast<bool>(in >> count) && count <= 1000000;
        }

        if (ok)
        {
            for (std::size_t i = 0; i < count; ++i)
            {
                WorldPosition p;
                int tile;

                if (!(in >> p.cx >> p.cy >> tile) || !Valid(p) || tile < 0 || tile >= 256 ||
                    !loadedHarvest.emplace(p.cx, p.cy, tile).second)
                {
                    ok = false;
                    break;
                }
            }
        }

        if (ok && version >= 21)
        {
            ok = loadedRegrowth.Read(in, loadedHarvest);
        }

        if (ok && version >= 2)
        {
            ok = loadedCombat.Read(in);
        }

        if (ok && version >= 8)
        {
            ok = loadedJourney.Read(in) && loadedCombat.Wilderness() == loadedJourney.Away() &&
                 loadedCombat.seed == loadedJourney.RegionSeed(loadedJourney.ActiveRegion()) &&
                 loadedJourney.BindCombat(loadedCombat);
        }

        if (ok && version >= 9)
        {
            ok = loadedRpg.Read(in, loadedCombat.level);
            if (ok)
            {
                ok = loadedRpg.Journal().ValidRuinsEvidence(
                    loadedJourney.RuinsEvidence(loadedCombat));
            }
        }

        if (ok && version >= 12)
        {
            ok = loadedSkills.Read(in, loadedCombat.level);
        }

        if (ok && version >= 3)
        {
            ok = loadedSociety.Read(in);
        }

        if (ok && version >= 16)
        {
            for (const auto& story : WorldStories::Catalog())
            {
                const auto* definition = Quests::Find(story.id);
                const auto* bond = loadedSociety.bonds.Find(story.giver, story.partner);
                const bool reconciled =
                    loadedRpg.Journal().Count(story.id, definition->objectives.size() - 1) != 0;
                if (!bond || bond->reconciled != reconciled)
                {
                    ok = false;
                    break;
                }
            }
        }

        if (ok && version >= 11)
        {
            ok = loadedRelationships.Read(in, loadedSociety, loadedRpg);
        }

        if (ok && version >= 17)
        {
            ok = loadedEconomy.Read(in) && loadedEconomy.ValidateCargo(loadedSociety);
        }
        else if (ok)
        {
            loadedEconomy.Initialize();
        }

        if (ok && version >= 23)
        {
            ok = loadedLivingWorld.Read(in);
        }
        if (ok && version >= 24)
        {
            ok = loadedPatrolContracts.Read(in) &&
                 loadedPatrolContracts.Validate(loadedEconomy, loadedSociety);
        }
        else if (ok)
        {
            loadedPatrolContracts.SeedCargo(loadedEconomy);
        }

        if (ok && version >= 25)
        {
            ok = loadedRoadEvents.Read(in) &&
                 loadedRoadEvents.Validate(loadedPatrolContracts, loadedEconomy, loadedSociety);
        }

        if (ok && version >= 26)
        {
            ok = loadedConvoyAmbush.Read(in) &&
                 loadedConvoyAmbush.Validate(loadedPatrolContracts, loadedRoadEvents, loadedEconomy,
                                             loadedSociety);
        }

        if (ok && version >= 27)
        {
            ok = loadedCargoRecovery.Read(in);
        }
        if (ok)
        {
            ok = loadedCargoRecovery.Validate(loadedPatrolContracts, loadedEconomy, loadedSociety);
            if (ok && loadedCargoRecovery.Active())
            {
                ok = !loadedRoadEvents.Active() &&
                     (!loadedConvoyAmbush.Active() ||
                      (!loadedCargoRecovery.crewWorking &&
                       (loadedConvoyAmbush.slot == loadedCargoRecovery.slot &&
                        loadedConvoyAmbush.trip == loadedCargoRecovery.trip)));
            }
        }

        if (ok && version >= 4)
        {
            std::string marker;
            ok = static_cast<bool>(in >> marker >> count) && marker == "APPEARANCES_V1" &&
                 count <= 100500;
            for (std::size_t i = 0; ok && i < count; ++i)
            {
                std::string id;
                Models::Appearance appearance;
                ok = static_cast<bool>(in >> std::quoted(id) >>
                                       std::quoted(appearance.catalogVersion) >>
                                       appearance.palette) &&
                     !id.empty() && id.size() <= 128 && !appearance.catalogVersion.empty() &&
                     appearance.catalogVersion.size() <= 64 && appearance.palette >= 0 &&
                     appearance.palette <= 100000;
                for (int& part : appearance.parts)
                {
                    ok = ok && static_cast<bool>(in >> part) && part >= 0 && part <= 100000;
                }
                if (ok)
                {
                    ok = loadedAppearances.emplace(id, std::move(appearance)).second;
                }
            }
        }

        std::string end;

        if (ok)
        {
            ok = static_cast<bool>(in >> end) && end == "END";
        }

        if (ok)
        {
            in >> std::ws;
            ok = in.eof();
        }

        if (!ok)
        {
            saveStatus = "저장 오류: 원본 보존 중, 복구 후 재시작 필요";

            return;
        }

        player = loadedPlayer;
        mood = loadedMood;
        harvested = std::move(loadedHarvest);
        regrowth = std::move(loadedRegrowth);
        combat = std::move(loadedCombat);
        journey = std::move(loadedJourney);
        rpg = std::move(loadedRpg);
        skills = std::move(loadedSkills);
        relationships = std::move(loadedRelationships);
        combat.ConfigureBuild(rpg.Build());
        combat.ConfigureSkills(skills);
        journey.Initialize(combat.seed);
        society = std::move(loadedSociety);
        economy = std::move(loadedEconomy);
        livingWorld = std::move(loadedLivingWorld);
        patrolContracts = std::move(loadedPatrolContracts);
        roadEvents = std::move(loadedRoadEvents);
        convoyAmbush = std::move(loadedConvoyAmbush);
        cargoRecovery = std::move(loadedCargoRecovery);
        appearances = std::move(loadedAppearances);
        if (version < 5)
        {
            const auto previous = appearances.find("life/" + std::to_string(retiredCount));
            if (previous != appearances.end())
            {
                appearances.emplace("player", previous->second);
            }
            for (auto it = appearances.begin(); it != appearances.end();)
            {
                it = it->first.compare(0, 5, "life/") == 0 ? appearances.erase(it) : std::next(it);
            }
        }
        needsBackup = version != CurrentVersion;
        writable = true;
        saveStatus = "세계 저장 불러오기 완료";
    }

private:

    // Captured on the game thread. The writer owns these copies and never reads live state.
    struct SaveSnapshot
    {
        WorldPosition player;
        int mood;
        std::set<Harvest> harvested;
        ResourceRegrowth regrowth;
        LevelOneCombat combat;
        HuntingJourney journey;
        RpgProgress rpg;
        PlayerSkills skills;
        VillageSociety society;
        VillageEconomy economy;
        LivingWorld livingWorld;
        PatrolContracts patrolContracts;
        ConvoyRoadEvents roadEvents;
        ConvoyAmbush convoyAmbush;
        CargoRecovery cargoRecovery;
        NpcRelationships relationships;
        std::map<std::string, Models::Appearance> appearances;

        explicit SaveSnapshot(const LegacyState& state)
            : player(state.player), mood(state.mood), harvested(state.harvested),
              regrowth(state.regrowth.SnapshotForSave()), combat(state.combat),
              journey(state.journey.SnapshotForSave()), rpg(state.rpg), skills(state.skills),
              society(state.society), economy(state.economy), livingWorld(state.livingWorld),
              patrolContracts(state.patrolContracts), roadEvents(state.roadEvents),
              convoyAmbush(state.convoyAmbush), cargoRecovery(state.cargoRecovery),
              relationships(state.relationships), appearances(state.appearances)
        {
        }

        std::string Serialize() const
        {
            std::ostringstream out;
            out << std::setprecision(17) << "LEGACY_V" << CurrentVersion << " 20260908\n";
            WritePosition(out, player);
            out << mood << '\n';
            out << harvested.size() << '\n';
            for (const auto& h : harvested)
            {
                out << std::get<0>(h) << ' ' << std::get<1>(h) << ' ' << std::get<2>(h) << '\n';
            }
            regrowth.Write(out);
            combat.Write(out);
            journey.Write(out);
            rpg.Write(out);
            skills.Write(out);
            society.Write(out);
            relationships.Write(out);
            economy.Write(out);
            livingWorld.Write(out);
            patrolContracts.Write(out);
            roadEvents.Write(out);
            convoyAmbush.Write(out);
            cargoRecovery.Write(out);
            out << "APPEARANCES_V1 " << appearances.size() << '\n';
            for (const auto& pair : appearances)
            {
                out << std::quoted(pair.first) << ' ' << std::quoted(pair.second.catalogVersion)
                    << ' ' << pair.second.palette;
                for (const int part : pair.second.parts)
                {
                    out << ' ' << part;
                }
                out << '\n';
            }
            out << "END\n";
            if (!out)
            {
                throw std::runtime_error("Save snapshot serialization failed");
            }
            return out.str();
        }
    };

public:

    bool Save()
    {
        if (!writable)
        {
            return false;
        }

        const auto start = std::chrono::steady_clock::now();
        try
        {
            const std::shared_ptr<const SaveSnapshot> snapshot =
                std::make_shared<SaveSnapshot>(*this);
            if (!writer)
            {
                writer.reset(new SaveWriter(path, needsBackup));
            }
            if (!writer->Submit(
                    [snapshot]
                    {
                        return snapshot->Serialize();
                    }))
            {
                saveStatus = "저장 실패: 저장 작업이 종료 중임";
                return false;
            }
        }
        catch (const std::exception& error)
        {
            saveStatus = "저장 실패: 작업 시작 오류";
            RenderDiagnostics::Get().Event(std::string("save_request_failed reason=") +
                                           error.what());
            return false;
        }
        saveStatus = "저장 대기";
        RenderDiagnostics::Get().Event("save_capture_ms=" +
                                       std::to_string(std::chrono::duration<double, std::milli>(
                                                          std::chrono::steady_clock::now() - start)
                                                          .count()));
        return true;
    }

    void PollSave()
    {
        if (!writer)
        {
            return;
        }
        const auto status = writer->Poll();
        saveStatus = status.failed                          ? "저장 실패: 최신 스냅샷으로 재시도 중"
                     : status.committed == status.requested ? "저장 완료"
                                                            : "저장 대기";
        if (status.attempts != reportedAttempt)
        {
            reportedAttempt = status.attempts;
            RenderDiagnostics::Get().Event(
                "save_write_ms=" + std::to_string(status.writeMilliseconds) +
                " serialize_ms=" + std::to_string(status.serializeMilliseconds) +
                " committed=" + std::to_string(status.committed) + " requested=" +
                std::to_string(status.requested) + " success=" + std::to_string(!status.failed));
        }
    }

    bool WaitForSave()
    {
        if (!writable || !writer)
        {
            return false;
        }
        const bool success = writer->Flush();
        PollSave();
        return success;
    }

    bool FlushSave()
    {
        if (!writer)
        {
            return true;
        }
        const bool success = writer->Finish();
        PollSave();
        return success;
    }
};
