#pragma once

#include "RpgProgress.h"
#include "VillageSociety.h"
#include <map>
#include <utility>

// Stable resident IDs own personal memories independently of housing, migration and combat regions.
class NpcRelationships
{
public:

    struct Memory
    {
        unsigned flags = 0;
        int belief = 0, heardChoice = 0;
    };

    Memory Get(unsigned id) const
    {
        const auto found = m_Memories.find(id);
        return found == m_Memories.end() ? Memory{} : found->second;
    }

    static int BeliefEffect(int personality, int belief)
    {
        if (belief == 1)
        {
            const int effects[] = {4, 2, -1};
            return effects[personality];
        }
        if (belief == 2)
        {
            const int effects[] = {-3, 0, 4};
            return effects[personality];
        }
        return 0;
    }

    int Score(const VillageSociety::Resident& resident, const RpgProgress& rpg) const
    {
        const auto memory = Get(resident.id);
        int score = (memory.flags & 1u ? 2 : 0) + (memory.flags & 2u ? 4 : 0) +
                    BeliefEffect(resident.personality, memory.belief);
        if (resident.id == RpgProgress::GiverId)
        {
            score += rpg.Trust();
        }
        else if (memory.heardChoice)
        {
            const int helped[] = {6, 3, 1}, kept[] = {-6, -3, 3};
            score +=
                memory.heardChoice == 1 ? helped[resident.personality] : kept[resident.personality];
        }
        return score;
    }

    static const char* Label(int score)
    {
        return score <= -5 ? "경계" : score >= 8 ? "호의" : "보통";
    }

    bool Greet(unsigned id)
    {
        if (Get(id).flags & 1u)
        {
            return false;
        }
        m_Memories[id].flags |= 1u;
        m_Dirty = true;
        return true;
    }

    bool ChooseBelief(unsigned id, int belief)
    {
        if (belief < 1 || belief > 2 || Get(id).belief != 0)
        {
            return false;
        }
        m_Memories[id].belief = belief;
        m_Dirty = true;
        return true;
    }

    static unsigned GiftMaterial(const VillageSociety::Resident& resident)
    {
        return resident.personality == 2 ? 1u : 0u;
    }

    static unsigned GiftQuantity(const VillageSociety::Resident& resident)
    {
        return resident.personality == 2 ? 1u : 2u;
    }

    bool CanGive(const VillageSociety::Resident& resident, const RpgProgress& rpg) const
    {
        return !(Get(resident.id).flags & 2u) &&
               rpg.CanSpendMaterial(GiftMaterial(resident), GiftQuantity(resident));
    }

    bool Give(const VillageSociety::Resident& resident, RpgProgress& rpg)
    {
        if (!CanGive(resident, rpg))
        {
            return false;
        }
        // Allocate the memory before spending a material, then update both in the same snapshot.
        const auto inserted = m_Memories.emplace(resident.id, Memory{});
        if (!rpg.SpendMaterial(GiftMaterial(resident), GiftQuantity(resident)))
        {
            if (inserted.second)
            {
                m_Memories.erase(inserted.first);
            }
            return false;
        }
        inserted.first->second.flags |= 2u;
        m_Dirty = true;
        return true;
    }

    bool Observe(const VillageSociety::Resident& resident, const RpgProgress& rpg)
    {
        if (resident.id == RpgProgress::GiverId || Get(resident.id).heardChoice)
        {
            return false;
        }
        const auto& news = resident.known[0];
        if (!news.version || news.rumor)
        {
            return false;
        }
        const int choice = news.topic == 3 && rpg.QuestState() == RpgProgress::Quest::Helped ? 1
                           : news.topic == 4 && rpg.QuestState() == RpgProgress::Quest::Kept ? 2
                                                                                             : 0;
        if (!choice)
        {
            return false;
        }
        m_Memories[resident.id].heardChoice = choice;
        m_Dirty = true;
        return true;
    }

    bool TakeDirty()
    {
        const bool dirty = m_Dirty;
        m_Dirty = false;
        return dirty;
    }

    void Write(std::ostream& out) const
    {
        out << "NPC_RELATIONS_V1 " << m_Memories.size() << '\n';
        for (const auto& entry : m_Memories)
        {
            out << entry.first << ' ' << entry.second.flags << ' ' << entry.second.belief << ' '
                << entry.second.heardChoice << '\n';
        }
    }

    bool Read(std::istream& in, const VillageSociety& society, const RpgProgress& rpg)
    {
        NpcRelationships loaded;
        std::string marker;
        std::size_t count = 0;
        if (!(in >> marker >> count) || marker != "NPC_RELATIONS_V1" ||
            count > society.residents.size())
        {
            return false;
        }
        for (std::size_t i = 0; i < count; ++i)
        {
            unsigned id = 0;
            Memory memory;
            if (!(in >> id >> memory.flags >> memory.belief >> memory.heardChoice) ||
                !society.FindResident(id) || memory.flags > 3 || memory.belief < 0 ||
                memory.belief > 2 || memory.heardChoice < 0 || memory.heardChoice > 2 ||
                (!memory.flags && !memory.belief && !memory.heardChoice) ||
                (id == RpgProgress::GiverId && memory.heardChoice) ||
                (memory.heardChoice == 1 && rpg.QuestState() != RpgProgress::Quest::Helped) ||
                (memory.heardChoice == 2 && rpg.QuestState() != RpgProgress::Quest::Kept) ||
                !loaded.m_Memories.emplace(id, memory).second)
            {
                return false;
            }
        }
        *this = std::move(loaded);
        return true;
    }

private:

    std::map<unsigned, Memory> m_Memories;
    bool m_Dirty = false;
};
