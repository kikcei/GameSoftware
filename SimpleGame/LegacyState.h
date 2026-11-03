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
#include <set>
#include <string>
#include <tuple>
#include <vector>
#include "LevelOneCombat.h"
#include "VillageSociety.h"
#include "ModelAppearance.h"
#include <map>

// Prototype rules: explicit role-play mood, observed movement, and a short trail.
// These values describe the played character, not the user's real emotions.
struct LifePosition
{
    std::int64_t cx = 0, cy = 0;
    double x = 8, y = 11;
};

struct LifeRecord
{
    double seconds = 0, distance = 0, runSeconds = 0, movingSeconds = 0;
    unsigned gathered = 0;
    int mood = 0;
    std::vector<LifePosition> trail;
};

struct Successor
{
    LifePosition position;
    LifeRecord life;
    std::size_t waypoint = 0;
    int direction = -1;
};

class LegacyState
{
    std::wstring path;
    bool writable = false;
    bool needsBackup = false;
    HANDLE lock = INVALID_HANDLE_VALUE;

    static bool Valid(const LifePosition& p)
    {
        const std::int64_t bound = 1000000000000LL;

        return p.cx >= -bound && p.cx <= bound && p.cy >= -bound && p.cy <= bound &&
               std::isfinite(p.x) && std::isfinite(p.y) && p.x >= 0 && p.x < 16 && p.y >= 0 &&
               p.y < 16;
    }

    static bool ReadPosition(std::istream& in, LifePosition& p)
    {
        return static_cast<bool>(in >> p.cx >> p.cy >> p.x >> p.y) && Valid(p);
    }

    static void WritePosition(std::ostream& out, const LifePosition& p)
    {
        out << p.cx << ' ' << p.cy << ' ' << p.x << ' ' << p.y << '\n';
    }

    static bool ReadLife(std::istream& in, LifeRecord& life)
    {
        std::size_t count = 0;

        if (!(in >> life.seconds >> life.distance >> life.runSeconds >> life.movingSeconds >>
              life.gathered >> life.mood >> count))
        {
            return false;
        }

        if (!std::isfinite(life.seconds) || !std::isfinite(life.distance) ||
            !std::isfinite(life.runSeconds) || !std::isfinite(life.movingSeconds) ||
            life.seconds < 0 || life.distance < 0 || life.runSeconds < 0 ||
            life.movingSeconds < 0 || life.runSeconds > life.movingSeconds + .01 ||
            life.movingSeconds > life.seconds + .01 || life.mood < 0 || life.mood > 2 || count > 65)
        {
            return false;
        }

        life.trail.resize(count);

        for (auto& p : life.trail)
        {
            if (!ReadPosition(in, p))
            {
                return false;
            }
        }

        return true;
    }

    static void WriteLife(std::ostream& out, const LifeRecord& life)
    {
        out << life.seconds << ' ' << life.distance << ' ' << life.runSeconds << ' '
            << life.movingSeconds << ' ' << life.gathered << ' ' << life.mood << ' '
            << life.trail.size() << '\n';

        for (const auto& p : life.trail)
        {
            WritePosition(out, p);
        }
    }

public:

    using Harvest = std::tuple<std::int64_t, std::int64_t, int>;
    LifePosition player;
    LifeRecord current;
    std::vector<Successor> people;
    std::set<Harvest> harvested;
    std::string saveStatus = "저장 준비 전";
    LevelOneCombat combat;
    VillageSociety society;
    std::map<std::string, Models::Appearance> appearances;

    ~LegacyState()
    {
        if (lock != INVALID_HANDLE_VALUE)
        {
            CloseHandle(lock);
        }
    }

    static const char* Mood(int mood)
    {
        return mood == 1 ? "GRIEF" : (mood == 2 ? "RESOLVE" : "CALM");
    }

    static const char* MoodLabel(int mood)
    {
        return mood == 1 ? "슬픔" : (mood == 2 ? "결의" : "평온");
    }

    static const char* Trait(const LifeRecord& life)
    {
        if (life.gathered >= 3)
        {
            return "GATHERER";
        }

        if (life.runSeconds > life.movingSeconds * .55 && life.movingSeconds > 2)
        {
            return "RESTLESS";
        }

        if (life.distance > 12)
        {
            return "WANDERER";
        }

        return "WATCHFUL";
    }

    static const char* TraitLabel(const LifeRecord& life)
    {
        // Keep machine-readable monitoring identifiers independent of UI language.
        const std::string trait = Trait(life);
        if (trait == "GATHERER")
        {
            return "채집가";
        }
        if (trait == "RESTLESS")
        {
            return "분주함";
        }
        if (trait == "WANDERER")
        {
            return "방랑자";
        }
        return "관찰자";
    }

    static double RelativeX(const LifePosition& p, std::int64_t origin)
    {
        return static_cast<double>(p.cx - origin) * 16 + p.x;
    }

    static double RelativeY(const LifePosition& p, std::int64_t origin)
    {
        return static_cast<double>(p.cy - origin) * 16 + p.y;
    }

    static void Normalize(LifePosition& p)
    {
        while (p.x < 0)
        {
            p.x += 16;
            --p.cx;
        }

        while (p.x >= 16)
        {
            p.x -= 16;
            ++p.cx;
        }

        while (p.y < 0)
        {
            p.y += 16;
            --p.cy;
        }

        while (p.y >= 16)
        {
            p.y -= 16;
            ++p.cy;
        }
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
        LifePosition loadedPlayer;
        LifeRecord loadedLife;
        std::vector<Successor> loadedPeople;
        std::set<Harvest> loadedHarvest;
        LevelOneCombat loadedCombat;
        VillageSociety loadedSociety;
        std::map<std::string, Models::Appearance> loadedAppearances;
        std::string magic;
        unsigned seed = 0;
        std::size_t count = 0;
        bool ok = static_cast<bool>(in >> magic >> seed) &&
                  (magic == "LEGACY_V1" || magic == "LEGACY_V2" || magic == "LEGACY_V3" ||
                   magic == "LEGACY_V4") &&
                  seed == 20260908 && ReadPosition(in, loadedPlayer) && ReadLife(in, loadedLife);

        if (ok)
        {
            ok = static_cast<bool>(in >> count) && count <= 100000;
        }

        if (ok)
        {
            loadedPeople.resize(count);

            for (auto& npc : loadedPeople)
            {
                if (!ReadPosition(in, npc.position) || !ReadLife(in, npc.life) ||
                    !(in >> npc.waypoint >> npc.direction) || npc.life.trail.empty() ||
                    npc.waypoint >= npc.life.trail.size() ||
                    (npc.direction != -1 && npc.direction != 1))
                {
                    ok = false;
                    break;
                }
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
                LifePosition p;
                int tile;

                if (!(in >> p.cx >> p.cy >> tile) || !Valid(p) || tile < 0 || tile >= 256 ||
                    !loadedHarvest.emplace(p.cx, p.cy, tile).second)
                {
                    ok = false;
                    break;
                }
            }
        }

        if (ok && magic != "LEGACY_V1")
        {
            ok = loadedCombat.Read(in);
        }

        if (ok && (magic == "LEGACY_V3" || magic == "LEGACY_V4"))
        {
            ok = loadedSociety.Read(in);
        }

        if (ok && magic == "LEGACY_V4")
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
        current = loadedLife;
        people = std::move(loadedPeople);
        harvested = std::move(loadedHarvest);
        combat = std::move(loadedCombat);
        society = std::move(loadedSociety);
        appearances = std::move(loadedAppearances);
        needsBackup = magic != "LEGACY_V4";
        writable = true;
        saveStatus = "세계와 전승 기록 불러오기 완료";
    }

    bool Save()
    {
        if (!writable)
        {
            return false;
        }

        if (needsBackup)
        {
            if (!CopyFileW(path.c_str(), (path + L".pre-v4.bak").c_str(), TRUE) &&
                GetLastError() != ERROR_FILE_EXISTS)
            {
                saveStatus = "저장 실패: 이전 버전을 백업할 수 없음";

                return false;
            }

            needsBackup = false;
        }

        std::wstring temp = path + L".tmp";
        std::ofstream out(temp.c_str(), std::ios::trunc);
        out << std::setprecision(17) << "LEGACY_V4 20260908\n";
        WritePosition(out, player);
        WriteLife(out, current);
        out << people.size() << '\n';

        for (const auto& npc : people)
        {
            WritePosition(out, npc.position);
            WriteLife(out, npc.life);
            out << npc.waypoint << ' ' << npc.direction << '\n';
        }

        out << harvested.size() << '\n';

        for (const auto& h : harvested)
        {
            out << std::get<0>(h) << ' ' << std::get<1>(h) << ' ' << std::get<2>(h) << '\n';
        }

        combat.Write(out);
        society.Write(out);
        out << "APPEARANCES_V1 " << appearances.size() << '\n';
        for (const auto& pair : appearances)
        {
            out << std::quoted(pair.first) << ' ' << std::quoted(pair.second.catalogVersion) << ' '
                << pair.second.palette;
            for (const int part : pair.second.parts)
            {
                out << ' ' << part;
            }
            out << '\n';
        }
        out << "END\n";
        out.flush();
        bool ok = static_cast<bool>(out);
        out.close();
        ok = ok && !out.fail();

        if (!ok || !MoveFileExW(temp.c_str(), path.c_str(),
                                MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        {
            saveStatus = "저장 실패: 진행 상황이 아직 저장되지 않음";

            return false;
        }

        saveStatus = "저장 완료 / 전승 기록 보존";

        return true;
    }
};
