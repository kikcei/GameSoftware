#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <istream>
#include <ostream>
#include <string>

// Global player progression and clocks. Region combat snapshots never own these resources.
class PlayerSkills
{
public:

    enum class Id
    {
        Bolt,
        Ward,
        Reclaim,
        Dash,
        Surge,
        Count
    };
    enum class Status
    {
        Ready,
        Unlearned,
        Cooldown,
        Mana,
        NoTarget,
        Blocked,
        SafeArea,
        Dead
    };

    static bool Valid(Id id)
    {
        return static_cast<unsigned>(id) < static_cast<unsigned>(Id::Count);
    }

    int Rank(Id id) const
    {
        return !Valid(id) ? 0 : Basic(id) ? 1 : m_Ranks[static_cast<unsigned>(id)];
    }

    static bool Basic(Id id)
    {
        return id == Id::Dash || id == Id::Surge;
    }

    float Remaining(Id id) const
    {
        return Valid(id) ? m_Cooldowns[static_cast<unsigned>(id)] : 0;
    }

    float Mana() const
    {
        return m_Mana;
    }

    float WardRemaining() const
    {
        return m_Ward;
    }

    float FlashRemaining() const
    {
        return m_Flash;
    }

    float EvasionRemaining() const
    {
        return m_Evasion;
    }

    Id FlashSkill() const
    {
        return m_LastCast;
    }

    static int EarnedPoints(int level)
    {
        return (std::min)(9, 1 + ((std::max)(1, level) - 1) / 5);
    }

    int SpentPoints() const
    {
        return m_Ranks[0] + m_Ranks[1] + m_Ranks[2];
    }

    int FreePoints(int level) const
    {
        return (std::max)(0, EarnedPoints(level) - SpentPoints());
    }

    static const char* Name(Id id)
    {
        switch (id)
        {
        case Id::Bolt:
            return "공명탄";
        case Id::Ward:
            return "연금 보호막";
        case Id::Reclaim:
            return "생명 환원";
        case Id::Dash:
            return "잔향 도약";
        case Id::Surge:
            return "공명 파열";
        default:
            return "";
        }
    }

    static const char* Key(Id id)
    {
        return id == Id::Bolt      ? "Z"
               : id == Id::Ward    ? "X"
               : id == Id::Reclaim ? "V"
               : id == Id::Dash    ? "Space"
                                   : "F";
    }

    static float Cost(Id id)
    {
        return id == Id::Bolt      ? 20.f
               : id == Id::Ward    ? 30.f
               : id == Id::Reclaim ? 35.f
               : id == Id::Dash    ? 15.f
                                   : 25.f;
    }

    static float Cooldown(Id id)
    {
        return id == Id::Bolt      ? 4.f
               : id == Id::Ward    ? 12.f
               : id == Id::Reclaim ? 10.f
               : id == Id::Dash    ? 5.f
                                   : 7.f;
    }

    static int BoltPercent(int rank)
    {
        return 50 + 25 * rank;
    }

    static int WardPercent(int rank)
    {
        return 20 + 10 * rank;
    }

    static int ReclaimPercent(int rank)
    {
        return 80 + 40 * rank;
    }

    static int AbsorbPercent(int rank)
    {
        return 10 * rank;
    }

    static float WardDuration(int rank)
    {
        return rank > 0 ? 3.f + rank : 0.f;
    }

    static float ReclaimRadius()
    {
        return 3.6f;
    }

    float WardReduction() const
    {
        return m_Ward > 0 ? WardPercent(Rank(Id::Ward)) * .01f : 0.f;
    }

    static std::string Description(Id id, int rank)
    {
        std::string effect;
        if (id == Id::Bolt)
        {
            effect = "자동 조준한 적을 향해 3발. 각 탄은 현재 공격력의 " +
                     std::to_string(BoltPercent(rank)) + "% 피해.";
        }
        else if (id == Id::Ward)
        {
            effect = std::to_string(static_cast<int>(WardDuration(rank))) + "초 동안 받는 피해 " +
                     std::to_string(WardPercent(rank)) + "% 감소. 기존 보호 능력과 곱해서 적용.";
        }
        else if (id == Id::Reclaim)
        {
            effect = "주변 3.6타일 안 적에게 공격력 " + std::to_string(ReclaimPercent(rank)) +
                     "% 피해. 실제 준 피해의 " + std::to_string(AbsorbPercent(rank)) +
                     "%를 체력으로 환원.";
        }
        else if (id == Id::Dash)
        {
            effect = "마지막 이동 방향으로 최대 2.8타일 회피. 벽·교전 경계를 통과하지 않으며 "
                     "0.22초간 피해를 피합니다. 기본 전투술로 숙련점을 쓰지 않습니다.";
        }
        else
        {
            effect = "주변 3타일의 보이는 적에게 공격력 90% 피해. 일반 적을 밀쳐 거리를 "
                     "확보합니다. 기본 전투술로 숙련점을 쓰지 않습니다.";
        }
        return effect + " 마력 " + std::to_string(static_cast<int>(Cost(id))) + " / 대기 " +
               std::to_string(static_cast<int>(Cooldown(id))) + "초. 사냥터에서 사용.";
    }

    bool CanLearn(Id id, int level) const
    {
        return Valid(id) && !Basic(id) && Rank(id) < 3 && FreePoints(level) > 0 &&
               level >= 1 + Rank(id) * 5;
    }

    bool Learn(Id id, int level)
    {
        if (!CanLearn(id, level))
        {
            return false;
        }
        ++m_Ranks[static_cast<unsigned>(id)];
        m_Dirty = true;
        return true;
    }

    Status Check(Id id) const
    {
        if (!Valid(id) || !Rank(id))
        {
            return Status::Unlearned;
        }
        if (Remaining(id) > 0)
        {
            return Status::Cooldown;
        }
        return m_Mana < Cost(id) ? Status::Mana : Status::Ready;
    }

    std::string StateLabel(Id id) const
    {
        const auto status = Check(id);
        if (status == Status::Unlearned)
        {
            return "미습득";
        }
        if (status == Status::Cooldown)
        {
            return std::to_string(static_cast<int>(std::ceil(Remaining(id)))) + "초";
        }
        return status == Status::Mana ? "마력 부족" : "준비";
    }

    bool CommitCast(Id id)
    {
        if (Check(id) != Status::Ready)
        {
            return false;
        }
        m_Mana -= Cost(id);
        m_Cooldowns[static_cast<unsigned>(id)] = Cooldown(id);
        if (id == Id::Ward)
        {
            m_Ward = WardDuration(Rank(id));
        }
        if (id == Id::Dash)
        {
            m_Evasion = .22f;
        }
        m_LastCast = id;
        m_Flash = .45f;
        m_Dirty = true;
        return true;
    }

    void Update(float dt)
    {
        if (!std::isfinite(dt) || dt <= 0)
        {
            return;
        }
        dt = (std::min)(dt, .05f);
        const float beforeMana = m_Mana, beforeWard = m_Ward;
        m_Mana = (std::min)(100.f, m_Mana + dt * 6.f);
        m_Ward = (std::max)(0.f, m_Ward - dt);
        m_Flash = (std::max)(0.f, m_Flash - dt);
        const float beforeEvasion = m_Evasion;
        m_Evasion = (std::max)(0.f, m_Evasion - dt);
        m_Dirty = m_Dirty || beforeEvasion != m_Evasion;
        m_Dirty = m_Dirty || m_Mana != beforeMana || m_Ward != beforeWard;
        for (auto& remaining : m_Cooldowns)
        {
            const float before = remaining;
            remaining = (std::max)(0.f, remaining - dt);
            m_Dirty = m_Dirty || remaining != before;
        }
    }

    void CancelEffects()
    {
        m_Dirty = m_Dirty || m_Ward > 0 || m_Evasion > 0;
        m_Ward = m_Flash = m_Evasion = 0;
    }

    static const char* Message(Status status)
    {
        switch (status)
        {
        case Status::Ready:
            return "스킬을 사용했습니다.";
        case Status::Unlearned:
            return "K에서 먼저 스킬을 습득하세요.";
        case Status::Cooldown:
            return "스킬 재사용 대기 중입니다.";
        case Status::Mana:
            return "마력이 부족합니다.";
        case Status::NoTarget:
            return "같은 교전 구역의 시야 안에 유효한 대상이 없습니다.";
        case Status::Blocked:
            return "회피할 공간이 없습니다. 방향을 바꿔 주세요.";
        case Status::SafeArea:
            return "스킬은 사냥터에서만 사용할 수 있습니다.";
        case Status::Dead:
            return "쓰러진 상태에서는 사용할 수 없습니다.";
        }
        return "";
    }

    bool TakeDirty()
    {
        const bool dirty = m_Dirty;
        m_Dirty = false;
        return dirty;
    }

    void Write(std::ostream& out) const
    {
        out << "PLAYER_SKILLS_V2 " << m_Ranks[0] << ' ' << m_Ranks[1] << ' ' << m_Ranks[2] << ' '
            << m_Mana << ' ' << m_Cooldowns[0] << ' ' << m_Cooldowns[1] << ' ' << m_Cooldowns[2]
            << ' ' << m_Ward << ' ' << m_Cooldowns[3] << ' ' << m_Cooldowns[4] << ' ' << m_Evasion
            << '\n';
    }

    bool Read(std::istream& in, int level)
    {
        PlayerSkills loaded;
        std::string marker;
        if (!(in >> marker >> loaded.m_Ranks[0] >> loaded.m_Ranks[1] >> loaded.m_Ranks[2] >>
              loaded.m_Mana >> loaded.m_Cooldowns[0] >> loaded.m_Cooldowns[1] >>
              loaded.m_Cooldowns[2] >> loaded.m_Ward) ||
            (marker != "PLAYER_SKILLS_V1" && marker != "PLAYER_SKILLS_V2") ||
            !std::isfinite(loaded.m_Mana) || loaded.m_Mana < 0 || loaded.m_Mana > 100 ||
            !std::isfinite(loaded.m_Ward) || loaded.m_Ward < 0 || level < 1 || level > 50)
        {
            return false;
        }
        if (marker == "PLAYER_SKILLS_V2" &&
            (!(in >> loaded.m_Cooldowns[3] >> loaded.m_Cooldowns[4] >> loaded.m_Evasion) ||
             !std::isfinite(loaded.m_Evasion) || loaded.m_Evasion < 0 || loaded.m_Evasion > .22f ||
             loaded.m_Evasion > loaded.m_Cooldowns[3]))
        {
            return false;
        }
        for (unsigned i = 0; i < static_cast<unsigned>(Id::Count); ++i)
        {
            const Id id = static_cast<Id>(i);
            const int rank = loaded.Rank(id);
            const float remaining = loaded.m_Cooldowns[i];
            if (rank < 0 || rank > 3 || (rank && level < 1 + (rank - 1) * 5) ||
                !std::isfinite(remaining) || remaining < 0 || remaining > Cooldown(id) ||
                (!rank && remaining > 0))
            {
                return false;
            }
        }
        if (loaded.SpentPoints() > EarnedPoints(level) ||
            loaded.m_Ward > WardDuration(loaded.Rank(Id::Ward)) ||
            loaded.m_Ward > loaded.Remaining(Id::Ward))
        {
            return false;
        }
        *this = loaded;
        return true;
    }

private:

    std::array<int, 3> m_Ranks{{0, 0, 0}};
    std::array<float, 5> m_Cooldowns{{0, 0, 0, 0, 0}};
    float m_Mana = 100, m_Ward = 0, m_Flash = 0, m_Evasion = 0;
    Id m_LastCast = Id::Bolt;
    bool m_Dirty = false;
};
