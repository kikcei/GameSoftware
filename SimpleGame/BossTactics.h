#pragma once

// Transient encounter decisions; saved health and boss progress remain owned by combat.
namespace BossTactics
{
    enum class Pattern : unsigned
    {
        None,
        Charge,
        Volley,
        Ring,
        Roots,
        Sweep
    };

    inline Pattern Legacy(bool stageTwo, int arena)
    {
        return arena == 0   ? Pattern::Charge
               : arena == 1 ? (stageTwo ? Pattern::Volley : Pattern::Ring)
                            : (stageTwo ? Pattern::Sweep : Pattern::Roots);
    }

    inline Pattern Select(bool stageTwo, int arena, bool enraged, double distance, unsigned turn)
    {
        if (arena == 0)
        {
            return distance < 2.2 || (enraged && turn % 3 == 2 && distance < 3.2) ? Pattern::Sweep
                                                                                  : Pattern::Charge;
        }
        if (arena == 1)
        {
            return distance < 3.2 || (enraged && turn % 2 == 1) ? Pattern::Ring : Pattern::Volley;
        }
        if (!stageTwo)
        {
            return enraged && turn % 2 == 1 ? Pattern::Ring : Pattern::Roots;
        }
        return distance > 4.0 ? (enraged && turn % 2 == 1 ? Pattern::Volley : Pattern::Charge)
                              : Pattern::Sweep;
    }

    inline const char* Name(Pattern pattern)
    {
        switch (pattern)
        {
        case Pattern::Charge:
            return "꿰뚫는 돌진";
        case Pattern::Volley:
            return "갈라지는 공명탄";
        case Pattern::Ring:
            return "원형 공명탄";
        case Pattern::Roots:
            return "뿌리의 포위";
        case Pattern::Sweep:
            return "대지 충격파";
        default:
            return "거리를 재는 중";
        }
    }

    inline const char* Advice(Pattern pattern)
    {
        switch (pattern)
        {
        case Pattern::Charge:
            return "붉은 진로 옆으로 · Space 회피";
        case Pattern::Volley:
            return "고정된 조준선을 벗어나세요";
        case Pattern::Ring:
            return "탄 사이 틈으로 이동하세요";
        case Pattern::Roots:
            return "겹친 원을 벗어나세요";
        case Pattern::Sweep:
            return "큰 원 밖으로 · 공격 후 반격";
        default:
            return "예고를 보고 이동 · F 주변 공격";
        }
    }
} // namespace BossTactics
