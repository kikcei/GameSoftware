#pragma once

#include "QuestCatalog.h"
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <istream>
#include <map>
#include <ostream>
#include <utility>

class QuestJournal
{
public:

    struct Progress
    {
        Quests::Phase phase = Quests::Phase::Active;
        unsigned choice = 0;
        std::vector<unsigned> counts;
    };

    Quests::Phase Phase(const std::string& id) const
    {
        const auto found = m_Progress.find(id);
        return found == m_Progress.end() ? Quests::Phase::Dormant : found->second.phase;
    }

    unsigned Choice(const std::string& id) const
    {
        const auto found = m_Progress.find(id);
        return found == m_Progress.end() ? 0 : found->second.choice;
    }

    unsigned Count(const std::string& id, std::size_t objective) const
    {
        const auto found = m_Progress.find(id);
        return found == m_Progress.end() || objective >= found->second.counts.size()
                   ? 0
                   : found->second.counts[objective];
    }

    const std::string& Tracked() const
    {
        return m_Tracked;
    }

    unsigned BossMask() const
    {
        return m_BossMask;
    }

    bool CanAccept(const std::string& id) const
    {
        const auto* definition = Quests::Find(id);
        return definition && Phase(id) == Quests::Phase::Dormant &&
               (!*definition->prerequisite ||
                Phase(definition->prerequisite) == Quests::Phase::Completed);
    }

    const char* Status(const std::string& id) const
    {
        switch (Phase(id))
        {
        case Quests::Phase::Dormant:
            return CanAccept(id) ? "수락 가능" : "선행 의뢰 필요";
        case Quests::Phase::Active:
            return "진행 중";
        case Quests::Phase::Ready:
            return "보고·보상 수령 가능";
        case Quests::Phase::Completed:
            return "보상 수령 완료";
        }
        return "";
    }

    bool Accept(const std::string& id, const Quests::Access& access)
    {
        const auto* definition = Quests::Find(id);
        if (!definition || !CanAccept(id) || !Quests::Allowed(*definition, access))
        {
            return false;
        }
        Start(*definition);
        Track(id);
        return true;
    }

    bool CanClaim(const std::string& id, const Quests::Access& access) const
    {
        const auto* definition = Quests::Find(id);
        return definition && Phase(id) == Quests::Phase::Ready &&
               Quests::Allowed(*definition, access);
    }

    Quests::Reward Reward(const std::string& id) const
    {
        const auto* definition = Quests::Find(id);
        return definition ? definition->rewards[Choice(id)] : Quests::Reward{};
    }

    std::string RewardText(const std::string& id) const
    {
        const auto* definition = Quests::Find(id);
        if (definition && Quests::HasChoice(*definition) && Choice(id) == 0)
        {
            return definition->rewards[0].note;
        }
        const auto reward = Reward(id);
        return "경험치 " + std::to_string(reward.experience) + " / 동전 " +
               std::to_string(reward.coins) +
               (*reward.note ? std::string(" / ") + reward.note : "");
    }

    bool Claim(const std::string& id, const Quests::Access& access)
    {
        if (!CanClaim(id, access))
        {
            return false;
        }
        m_Progress[id].phase = Quests::Phase::Completed;
        Changed(id);
        std::string next;
        for (const auto& definition : Quests::Catalog())
        {
            if (definition.autoStart && id == definition.prerequisite && CanAccept(definition.id))
            {
                Start(definition);
                next = definition.id;
            }
        }
        if (m_Tracked == id)
        {
            if (next.empty() && id == QuestIds::BossReturn && CanAccept(QuestIds::RuinsSurvey))
            {
                next = QuestIds::RuinsSurvey;
            }
            const auto* completed = Quests::Find(id);
            if (next.empty() && completed && completed->region >= 0 &&
                completed->region + 1 < WorldStories::VillageCount)
            {
                next = WorldStories::Catalog()[completed->region + 1].id;
            }
            if (next.empty())
            {
                for (const auto& definition : Quests::Catalog())
                {
                    if (Phase(definition.id) == Quests::Phase::Active || CanAccept(definition.id))
                    {
                        next = definition.id;
                        break;
                    }
                }
            }
            if (!next.empty())
            {
                Track(next);
            }
        }
        return true;
    }

    bool Track(const std::string& id)
    {
        if (!Quests::Find(id) || id == m_Tracked)
        {
            return false;
        }
        m_Tracked = id;
        m_Dirty = true;
        return true;
    }

    bool PrepareChoice(const std::string& id, unsigned choice)
    {
        const auto* definition = Quests::Find(id);
        if (!definition || Phase(id) != Quests::Phase::Active || choice < 1 || choice > 2 ||
            Choice(id))
        {
            return false;
        }
        for (std::size_t i = 0; i < definition->objectives.size(); ++i)
        {
            if (definition->objectives[i].kind == Quests::Goal::ChoiceMade)
            {
                auto& progress = m_Progress[id];
                for (std::size_t preceding = 0; definition->ordered && preceding < i; ++preceding)
                {
                    if (progress.counts[preceding] < definition->objectives[preceding].target)
                    {
                        return false;
                    }
                }
                progress.choice = choice;
                Add(id, progress, i, definition->objectives[i].target);
                return true;
            }
        }
        return false;
    }

    void ImportErin(int legacyState)
    {
        if (!legacyState)
        {
            return;
        }
        Start(*Quests::Find(QuestIds::Erin));
        auto& progress = m_Progress[QuestIds::Erin];
        if (legacyState >= 2)
        {
            progress.choice = legacyState == 2 || legacyState == 4 ? 1 : 2;
            progress.counts[0] = 1;
            progress.phase = legacyState >= 4 ? Quests::Phase::Completed : Quests::Phase::Ready;
        }
        if (legacyState < 4)
        {
            m_Tracked = QuestIds::Erin;
        }
        m_Updates.clear();
        m_Dirty = false; // LegacyState will back up the old file before its first new snapshot.
    }

    bool CanReconcile(int village) const
    {
        const auto* story = WorldStories::At(village);
        if (!story || Phase(story->id) != Quests::Phase::Active)
        {
            return false;
        }
        const auto* definition = Quests::Find(story->id);
        const auto next = NextObjective(story->id);
        return definition && next < definition->objectives.size() &&
               definition->objectives[next].kind == Quests::Goal::ReconcileBond;
    }

    void Event(Quests::Goal kind, unsigned amount = 1, unsigned subject = 0)
    {
        if (!amount ||
            static_cast<unsigned>(kind) > static_cast<unsigned>(Quests::Goal::RuinsAttune) ||
            kind == Quests::Goal::Visit || kind == Quests::Goal::KnownSkill ||
            kind == Quests::Goal::BossKinds || kind == Quests::Goal::ChoiceMade ||
            kind == Quests::Goal::RuinsEntered || kind == Quests::Goal::RuinsSeals ||
            kind == Quests::Goal::RuinsCaptain)
        {
            return;
        }
        for (auto& entry : m_Progress)
        {
            if (entry.second.phase != Quests::Phase::Active)
            {
                continue;
            }
            const auto& definition = *Quests::Find(entry.first);
            for (std::size_t i = 0; i < definition.objectives.size(); ++i)
            {
                const auto& objective = definition.objectives[i];
                if (entry.second.counts[i] >= objective.target)
                {
                    continue;
                }
                if (objective.kind == kind &&
                    ((kind != Quests::Goal::NamedTalk && kind != Quests::Goal::ReconcileBond &&
                      kind != Quests::Goal::RuinsAttune) ||
                     objective.subject == subject))
                {
                    Add(entry.first, entry.second, i,
                        (std::min)(amount, objective.target - entry.second.counts[i]));
                }
                if (definition.ordered)
                {
                    break;
                }
            }
        }
    }

    void ObserveRuins(const Quests::RuinsEvidence& evidence)
    {
        const auto found = m_Progress.find(QuestIds::RuinsSurvey);
        if (found == m_Progress.end() || found->second.phase != Quests::Phase::Active)
        {
            return;
        }
        const unsigned values[] = {evidence.visited ? 1u : 0u, evidence.seals,
                                   evidence.captainDefeated ? 1u : 0u};
        const auto& definition = *Quests::Find(QuestIds::RuinsSurvey);
        for (std::size_t i = 0; i < 3; ++i)
        {
            const unsigned value = (std::min)(values[i], definition.objectives[i].target);
            if (value > found->second.counts[i])
            {
                Add(found->first, found->second, i, value - found->second.counts[i]);
            }
            if (found->second.counts[i] < definition.objectives[i].target)
            {
                break;
            }
        }
    }

    bool RuinsAttuned(unsigned index) const
    {
        return index < 3 && Count(QuestIds::RuinsRestoration, index + 2) != 0;
    }

    bool CanAttuneRuins(unsigned index) const
    {
        return index < 3 && Phase(QuestIds::RuinsRestoration) == Quests::Phase::Active &&
               NextObjective(QuestIds::RuinsRestoration) == index + 2;
    }

    bool AttuneRuins(unsigned index)
    {
        if (!CanAttuneRuins(index))
        {
            return false;
        }
        Event(Quests::Goal::RuinsAttune, 1, index);
        return RuinsAttuned(index);
    }

    bool ValidRuinsEvidence(const Quests::RuinsEvidence& evidence) const
    {
        return Count(QuestIds::RuinsSurvey, 0) <= (evidence.visited ? 1u : 0u) &&
               Count(QuestIds::RuinsSurvey, 1) <= evidence.seals &&
               Count(QuestIds::RuinsSurvey, 2) <= (evidence.captainDefeated ? 1u : 0u) &&
               (!(RuinsAttuned(0) || RuinsAttuned(1) || RuinsAttuned(2)) ||
                evidence.captainDefeated);
    }

    void Observe(double x, double y, unsigned knownSkills, unsigned bossMask)
    {
        if (!std::isfinite(x) || !std::isfinite(y))
        {
            return;
        }
        const unsigned combined = m_BossMask | (bossMask & 7u);
        if (m_BossMask != combined)
        {
            m_BossMask = combined;
            m_Dirty = true;
        }
        unsigned bosses = 0;
        for (unsigned i = 0; i < 3; ++i)
        {
            bosses += (m_BossMask >> i) & 1u;
        }
        for (auto& entry : m_Progress)
        {
            if (entry.second.phase != Quests::Phase::Active)
            {
                continue;
            }
            const auto& definition = *Quests::Find(entry.first);
            for (std::size_t i = 0; i < definition.objectives.size(); ++i)
            {
                const auto& objective = definition.objectives[i];
                unsigned value = entry.second.counts[i];
                if (objective.kind == Quests::Goal::KnownSkill)
                {
                    value = (std::min)(objective.target, knownSkills);
                }
                if (objective.kind == Quests::Goal::BossKinds)
                {
                    value = bosses;
                }
                if (objective.kind == Quests::Goal::Visit &&
                    std::hypot(x - objective.x, y - objective.y) <= objective.radius)
                {
                    value = 1;
                }
                if (value > entry.second.counts[i])
                {
                    Add(entry.first, entry.second, i, value - entry.second.counts[i]);
                }
                if (definition.ordered && entry.second.counts[i] < objective.target)
                {
                    break;
                }
            }
        }
    }

    std::size_t NextObjective(const std::string& id) const
    {
        const auto* definition = Quests::Find(id);
        if (!definition)
        {
            return 0;
        }
        for (std::size_t i = 0; i < definition->objectives.size(); ++i)
        {
            if (Count(id, i) < definition->objectives[i].target)
            {
                return i;
            }
        }
        return definition->objectives.size();
    }

    std::string ObjectiveText(const std::string& id, std::size_t i) const
    {
        const auto* definition = Quests::Find(id);
        if (!definition || i >= definition->objectives.size())
        {
            return "";
        }
        return std::string(definition->objectives[i].text) + " " + std::to_string(Count(id, i)) +
               "/" + std::to_string(definition->objectives[i].target);
    }

    Quests::Hint NextHint(const std::string& id) const
    {
        const auto* definition = Quests::Find(id);
        const auto i = NextObjective(id);
        return definition && Phase(id) == Quests::Phase::Active && i < definition->objectives.size()
                   ? definition->objectives[i].hint
                   : Quests::Hint::Board;
    }

    std::vector<std::string> TakeUpdates()
    {
        std::vector<std::string> result;
        result.swap(m_Updates);
        return result;
    }

    bool TakeDirty()
    {
        const bool dirty = m_Dirty;
        m_Dirty = false;
        return dirty;
    }

    void Write(std::ostream& out) const
    {
        out << "QUEST_JOURNAL_V1 " << m_Progress.size() << ' ' << m_BossMask << ' '
            << std::quoted(m_Tracked) << '\n';
        for (const auto& entry : m_Progress)
        {
            out << std::quoted(entry.first) << ' ' << static_cast<unsigned>(entry.second.phase)
                << ' ' << entry.second.choice << ' ' << entry.second.counts.size();
            for (const auto count : entry.second.counts)
            {
                out << ' ' << count;
            }
            out << '\n';
        }
    }

    bool Read(std::istream& in)
    {
        QuestJournal loaded;
        std::string marker;
        std::size_t count = 0;
        if (!(in >> marker >> count >> loaded.m_BossMask >> std::quoted(loaded.m_Tracked)) ||
            marker != "QUEST_JOURNAL_V1" || count > Quests::Catalog().size() ||
            loaded.m_BossMask > 7 || !Quests::Find(loaded.m_Tracked))
        {
            return false;
        }
        for (std::size_t n = 0; n < count; ++n)
        {
            std::string id;
            unsigned phase = 0;
            std::size_t objectives = 0;
            Progress progress;
            if (!(in >> std::quoted(id) >> phase >> progress.choice >> objectives))
            {
                return false;
            }
            const auto* definition = Quests::Find(id);
            if (!definition || phase < 1 || phase > 3 ||
                objectives != definition->objectives.size() || progress.choice > 2)
            {
                return false;
            }
            progress.phase = static_cast<Quests::Phase>(phase);
            progress.counts.resize(objectives);
            bool all = true, preceding = true;
            unsigned bosses = 0;
            for (unsigned bit = 0; bit < 3; ++bit)
            {
                bosses += (loaded.m_BossMask >> bit) & 1u;
            }
            for (std::size_t i = 0; i < objectives; ++i)
            {
                if (!(in >> progress.counts[i]) ||
                    progress.counts[i] > definition->objectives[i].target ||
                    (definition->ordered && !preceding && progress.counts[i] != 0) ||
                    (definition->objectives[i].kind == Quests::Goal::BossKinds &&
                     progress.counts[i] > bosses) ||
                    (definition->objectives[i].kind == Quests::Goal::ChoiceMade &&
                     (progress.counts[i] == definition->objectives[i].target) !=
                         (progress.choice != 0)))
                {
                    return false;
                }
                preceding = preceding && progress.counts[i] == definition->objectives[i].target;
                all = all && progress.counts[i] == definition->objectives[i].target;
            }
            if (all != (progress.phase != Quests::Phase::Active) ||
                (!Quests::HasChoice(*definition) && progress.choice != 0) ||
                !loaded.m_Progress.emplace(id, std::move(progress)).second)
            {
                return false;
            }
        }
        for (const auto& entry : loaded.m_Progress)
        {
            const auto* definition = Quests::Find(entry.first);
            if (*definition->prerequisite &&
                loaded.Phase(definition->prerequisite) != Quests::Phase::Completed)
            {
                return false;
            }
        }
        *this = std::move(loaded);
        return true;
    }

private:

    std::map<std::string, Progress> m_Progress;
    std::string m_Tracked = QuestIds::Orientation;
    unsigned m_BossMask = 0;
    bool m_Dirty = false;
    std::vector<std::string> m_Updates;

    void Changed(const std::string& id)
    {
        m_Dirty = true;
        if (std::find(m_Updates.begin(), m_Updates.end(), id) == m_Updates.end())
        {
            m_Updates.push_back(id);
        }
    }

    void Start(const Quests::Definition& definition)
    {
        Progress progress;
        progress.counts.resize(definition.objectives.size(), 0);
        m_Progress.emplace(definition.id, std::move(progress));
        Changed(definition.id);
    }

    void Add(const std::string& id, Progress& progress, std::size_t i, unsigned amount)
    {
        if (!amount)
        {
            return;
        }
        const auto& definition = *Quests::Find(id);
        progress.counts[i] +=
            (std::min)(amount, definition.objectives[i].target - progress.counts[i]);
        bool all = true;
        for (std::size_t n = 0; n < progress.counts.size(); ++n)
        {
            all = all && progress.counts[n] >= definition.objectives[n].target;
        }
        if (all)
        {
            progress.phase = Quests::Phase::Ready;
        }
        Changed(id);
    }
};
