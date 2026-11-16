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

// Chunk-relative position used by world saves.
struct WorldPosition
{
    std::int64_t cx = 0, cy = 0;
    double x = 8, y = 11;
};

class LegacyState
{
    std::wstring path;
    bool writable = false;
    bool needsBackup = false;
    HANDLE lock = INVALID_HANDLE_VALUE;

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

    using Harvest = std::tuple<std::int64_t, std::int64_t, int>;
    WorldPosition player;
    int mood = 0;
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
        LevelOneCombat loadedCombat;
        VillageSociety loadedSociety;
        std::map<std::string, Models::Appearance> loadedAppearances;
        std::string magic;
        unsigned seed = 0;
        std::size_t count = 0;
        bool ok = static_cast<bool>(in >> magic >> seed) &&
                  (magic == "LEGACY_V1" || magic == "LEGACY_V2" || magic == "LEGACY_V3" ||
                   magic == "LEGACY_V4" || magic == "LEGACY_V5" || magic == "LEGACY_V6" ||
                   magic == "LEGACY_V7") &&
                  seed == 20260908 && ReadPosition(in, loadedPlayer);

        if (ok && (magic == "LEGACY_V5" || magic == "LEGACY_V6" || magic == "LEGACY_V7"))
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

        if (ok && magic != "LEGACY_V1")
        {
            ok = loadedCombat.Read(in);
        }

        if (ok && (magic == "LEGACY_V3" || magic == "LEGACY_V4" || magic == "LEGACY_V5" ||
                   magic == "LEGACY_V6" || magic == "LEGACY_V7"))
        {
            ok = loadedSociety.Read(in);
        }

        if (ok && (magic == "LEGACY_V4" || magic == "LEGACY_V5" || magic == "LEGACY_V6" ||
                   magic == "LEGACY_V7"))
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
        combat = std::move(loadedCombat);
        society = std::move(loadedSociety);
        appearances = std::move(loadedAppearances);
        if (magic != "LEGACY_V5" && magic != "LEGACY_V6" && magic != "LEGACY_V7")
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
        needsBackup = magic != "LEGACY_V7";
        writable = true;
        saveStatus = "세계 저장 불러오기 완료";
    }

    bool Save()
    {
        if (!writable)
        {
            return false;
        }

        if (needsBackup)
        {
            if (!CopyFileW(path.c_str(), (path + L".pre-v7.bak").c_str(), TRUE) &&
                GetLastError() != ERROR_FILE_EXISTS)
            {
                saveStatus = "저장 실패: 이전 버전을 백업할 수 없음";

                return false;
            }

            needsBackup = false;
        }

        std::wstring temp = path + L".tmp";
        std::ofstream out(temp.c_str(), std::ios::trunc);
        out << std::setprecision(17) << "LEGACY_V7 20260908\n";
        WritePosition(out, player);
        out << mood << '\n';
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

        saveStatus = "저장 완료";

        return true;
    }
};
