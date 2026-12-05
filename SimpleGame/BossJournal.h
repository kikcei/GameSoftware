#pragma once

#include "LevelOneCombat.h"
#include <string>

// Read-only views of the active region's existing boss/seal records, with no reward ownership.
namespace BossJournal
{
    struct Target
    {
        bool valid = false, seal = false;
        int arena = -1;
        double x = 0, y = 0;
        const char* name = "";
    };

    inline bool Valid(int arena)
    {
        return arena >= 0 && arena < LevelOneMap::BossArenaCount;
    }

    inline const char* Name(bool stageTwo, int arena)
    {
        if (!Valid(arena))
        {
            return "수호자";
        }
        static const char* names[] = {"회색 결투가", "연금원 시전자", "공허 기사대장"};
        return stageTwo ? names[arena] : LevelOneMap::BossArena(arena).name;
    }

    inline unsigned DefeatedMask(const LevelOneCombat& combat)
    {
        unsigned mask = 0;
        for (int i = 0; i < LevelOneMap::BossArenaCount; ++i)
        {
            if (combat.BossArenaDefeated(i))
            {
                mask |= 1u << i;
            }
        }
        return mask;
    }

    inline Target Goal(const LevelOneCombat& combat, int arena)
    {
        Target target;
        if (arena == LevelOneMap::BossArenaCount)
        {
            if (!combat.bossDefeated)
            {
                return target;
            }
            if (combat.StageTwo())
            {
                return {true, false, arena, 8, 11, "입구 포털 / E 귀환"};
            }
            if (combat.Wilderness())
            {
                return {true, false, arena, 40, 40, "신호대 / O 지역 기록"};
            }
            return {true, false, arena, 12, 11, "연금원 포털 / E 도전"};
        }
        if (!Valid(arena))
        {
            return target;
        }
        const bool stage = combat.StageTwo();
        const bool defeated = combat.BossArenaDefeated(arena);
        const bool seal = stage && arena < 2 && defeated && !combat.SealActive(arena);
        if ((!seal && defeated) || !combat.bossAwakened ||
            (stage && arena == 2 && !combat.FinalSealOpen()))
        {
            return target;
        }
        const auto position = LevelOneMap::BossArena(arena);
        target = {true,
                  seal,
                  arena,
                  static_cast<double>(position.x),
                  static_cast<double>(position.y),
                  seal ? "봉인 장치 / E 해제" : Name(stage, arena)};
        return target;
    }

    inline int Next(const LevelOneCombat& combat)
    {
        // Activate a defeated guardian's seal before sending the player to another fight.
        for (int i = 0; i < 2; ++i)
        {
            if (Goal(combat, i).seal)
            {
                return i;
            }
        }
        for (int i = 0; i < LevelOneMap::BossArenaCount; ++i)
        {
            if (Goal(combat, i).valid)
            {
                return i;
            }
        }
        return Goal(combat, LevelOneMap::BossArenaCount).valid ? LevelOneMap::BossArenaCount : -1;
    }

    inline std::string Status(const LevelOneCombat& combat, int arena)
    {
        if (arena == LevelOneMap::BossArenaCount)
        {
            return combat.bossDefeated ? "지역 토벌 완료 · 다음 여정"
                                       : "지역 수호자를 먼저 토벌하세요.";
        }
        if (!Valid(arena))
        {
            return "현재 지역을 확인하세요.";
        }
        if (Goal(combat, arena).seal)
        {
            return "토벌 완료 · 봉인 장치 해제 대기";
        }
        if (combat.BossArenaDefeated(arena))
        {
            return "토벌 기록 보존됨";
        }
        if (!combat.bossAwakened)
        {
            return "각성까지 일반 적 " +
                   std::to_string((std::max)(0, combat.BossKillsRequired() - combat.kills)) +
                   "마리";
        }
        if (combat.StageTwo() && arena == 2 && !combat.FinalSealOpen())
        {
            return "두 수비대장 토벌과 봉인 해제가 필요합니다.";
        }
        return "도전 가능 · Enter로 길잡이 설정";
    }

    inline const LevelOneCombat::Enemy* Find(const LevelOneCombat& combat, int arena)
    {
        for (const auto& enemy : combat.enemies)
        {
            if (enemy.boss && enemy.bossArena == arena && enemy.health > 0)
            {
                return &enemy;
            }
        }
        return nullptr;
    }

    inline std::string Describe(const LevelOneCombat& combat, int arena)
    {
        if (arena == LevelOneMap::BossArenaCount)
        {
            const auto target = Goal(combat, arena);
            return target.valid ? std::string(target.name) +
                                      "\n전리품을 회수한 뒤 표시된 거점으로 이동하세요.\nL 의뢰와 "
                                      "O 지역 기록에서 남은 부탁도 확인할 수 있습니다."
                                : "이 지역의 수호자를 모두 토벌하면 다음 거점으로 안내합니다.";
        }
        if (!Valid(arena))
        {
            return "현재 사냥터의 수호자를 확인하세요.";
        }
        const auto position = LevelOneMap::BossArena(arena);
        std::string text = Status(combat, arena) + "\n현재 사냥터 좌표 (" +
                           std::to_string(position.x) + "," + std::to_string(position.y) + ")\n";
        if (arena == 0)
        {
            text += "거리가 멀면 돌진, 가까우면 충격파. 각성 후 중거리 충격파도 섞습니다.\n진로 "
                    "옆으로 회피하고 공격 직후 접근하세요.";
        }
        else if (arena == 1)
        {
            text += "중거리 부채 탄막, 근거리 원형 탄막. 각성 후 원형 공격이 잦아집니다.\n고정된 "
                    "조준선과 탄 사이의 틈을 확인하세요.";
        }
        else if (combat.StageTwo())
        {
            text += "근거리 충격파와 원거리 돌진. 각성 후 지휘 탄막도 사용합니다.\n공격 직후 정면 "
                    "방어가 풀리는 순간을 노리세요.";
        }
        else
        {
            text += "조준 지점 주변의 뿌리 세 곳을 피하세요. 각성 후 원형 탄막을 섞습니다.\n겹친 "
                    "원 밖으로 이동한 뒤 반격하세요.";
        }
        text += "\n\n체력 50%에서 두 번째 단계. 붉은 예고는 0.9초 동안 조준을 고정합니다."
                "\nSpace 회피 · F 주변 공격 · X 보호막. K에서 마력과 대기를 확인하세요.";
        if (combat.BossArenaDefeated(arena))
        {
            text += "\n\n이 지역의 기존 토벌 기록입니다. 확인이나 추적으로 보상을 다시 지급하지 "
                    "않습니다.";
        }
        else
        {
            text += "\n\n전리품은 전장에 떨어지므로 처치 후 회수하세요. 구역을 이탈하면 진행 중인 "
                    "교전은 초기화됩니다.";
        }
        return text;
    }
} // namespace BossJournal
