#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <istream>
#include <ostream>
#include <string>
#include "VillageTrade.h"
#include "QuestJournal.h"

enum class FocusKind
{
    Simple,
    Ash,
    Spirit
};

struct RpgBuild
{
    FocusKind focus = FocusKind::Simple;
    int power = 0, vitality = 0, spirit = 0;
};

// Persistent player choices and inventory. Gameplay and presentation consume the same rules.
class RpgProgress
{
public:

    enum class Quest
    {
        Available,
        Gathering,
        ElixirPrepared,
        FocusPrepared,
        Helped,
        Kept
    };
    enum class Recipe
    {
        QuestElixir,
        QuestFocus,
        Tonic,
        SpiritFocus
    };
    static constexpr unsigned GiverId = 2;

    Quest QuestState() const
    {
        const auto phase = m_Journal.Phase(QuestIds::Erin);
        if (phase == Quests::Phase::Dormant)
        {
            return Quest::Available;
        }
        if (phase == Quests::Phase::Active)
        {
            return Quest::Gathering;
        }
        if (phase == Quests::Phase::Ready)
        {
            return m_Journal.Choice(QuestIds::Erin) == 1 ? Quest::ElixirPrepared
                                                         : Quest::FocusPrepared;
        }
        return m_Journal.Choice(QuestIds::Erin) == 1 ? Quest::Helped : Quest::Kept;
    }

    QuestJournal& Journal()
    {
        return m_Journal;
    }

    const QuestJournal& Journal() const
    {
        return m_Journal;
    }

    const RpgBuild& Build() const
    {
        return m_Build;
    }

    unsigned Herbs() const
    {
        return m_Materials[0];
    }

    unsigned Essence() const
    {
        return m_Materials[1];
    }

    unsigned Tonics() const
    {
        return m_Tonics;
    }

    unsigned Coins() const
    {
        return m_Coins;
    }

    static unsigned CoinLimit()
    {
        return 9999999;
    }

    bool CanGrantCoins(unsigned amount) const
    {
        return amount <= CoinLimit() - Coins();
    }

    bool GrantCoins(unsigned amount)
    {
        if (!CanGrantCoins(amount))
        {
            return false;
        }
        m_Coins += amount;
        m_Dirty = m_Dirty || amount != 0;
        return true;
    }

    bool CanSpendMaterials(unsigned herbs, unsigned essence) const
    {
        return herbs <= Herbs() && essence <= Essence();
    }

    bool SpendMaterials(unsigned herbs, unsigned essence)
    {
        if (!CanSpendMaterials(herbs, essence))
        {
            return false;
        }
        m_Materials[0] -= herbs;
        m_Materials[1] -= essence;
        m_Dirty = m_Dirty || herbs != 0 || essence != 0;
        return true;
    }

    unsigned ItemCount(VillageTrade::Item item) const
    {
        switch (item)
        {
        case VillageTrade::Item::Herb:
            return Herbs();
        case VillageTrade::Item::Essence:
            return Essence();
        case VillageTrade::Item::Tonic:
            return Tonics();
        }
        return 0;
    }

    VillageTrade::Status CheckTrade(unsigned offerIndex, unsigned quantity, unsigned price) const
    {
        using Status = VillageTrade::Status;
        const auto* offer = VillageTrade::Find(offerIndex);
        if (!offer || !VillageTrade::ValidQuantity(quantity) || price < quantity ||
            price > VillageTrade::MaxUnitPrice * quantity)
        {
            return Status::InvalidRequest;
        }
        const unsigned count = ItemCount(offer->item);
        if (offer->buying)
        {
            if (quantity > VillageTrade::Capacity(offer->item) - count)
            {
                return Status::InventoryFull;
            }
            return Coins() < price ? Status::NotEnoughCoins : Status::Ready;
        }
        if (count < quantity)
        {
            return Status::NotEnoughItems;
        }
        return price > CoinLimit() - Coins() ? Status::WalletFull : Status::Ready;
    }

private:

    friend class VillageEconomy;

    // The economy validates the displayed quote and market before committing either inventory.
    bool Trade(unsigned offerIndex, unsigned quantity, unsigned price)
    {
        if (CheckTrade(offerIndex, quantity, price) != VillageTrade::Status::Ready)
        {
            return false;
        }
        const auto& offer = *VillageTrade::Find(offerIndex);
        unsigned& count = offer.item == VillageTrade::Item::Herb      ? m_Materials[0]
                          : offer.item == VillageTrade::Item::Essence ? m_Materials[1]
                                                                      : m_Tonics;
        // Validate the whole batch before changing either side of the transaction.
        if (offer.buying)
        {
            m_Coins -= price;
            count += quantity;
        }
        else
        {
            count -= quantity;
            m_Coins += price;
        }
        m_Dirty = true;
        return true;
    }

public:

    unsigned Core() const
    {
        return QuestState() == Quest::Gathering ? 1u : 0u;
    }

    int Trust() const
    {
        return QuestState() == Quest::Helped ? 10 : QuestState() == Quest::Kept ? -5 : 0;
    }

    int SpentPoints() const
    {
        return m_Build.power + m_Build.vitality + m_Build.spirit;
    }

    int FreePoints(int level) const
    {
        return (std::max)(0, level - 1 - SpentPoints());
    }

    bool Owns(FocusKind focus) const
    {
        const unsigned index = static_cast<unsigned>(focus);
        return index <= 2 && (m_Owned & (1u << index)) != 0;
    }

    static const char* FocusName(FocusKind focus)
    {
        switch (focus)
        {
        case FocusKind::Ash:
            return "잿불 인장";
        case FocusKind::Spirit:
            return "흡혼 부적";
        default:
            return "기본 매개체";
        }
    }

    static const char* FocusEffect(FocusKind focus)
    {
        switch (focus)
        {
        case FocusKind::Ash:
            return "피해 +35% / 발사 간격 +25%";
        case FocusKind::Spirit:
            return "피해 -10% / 발사 간격 -20% / 영혼석 경험치의 10% 회복";
        default:
            return "기존 자동 조준·발사 능력";
        }
    }

    const char* Objective() const
    {
        switch (QuestState())
        {
        case Quest::Available:
            return "광장 게시판 또는 약제사 에린에게 E로 의뢰를 받으세요.";
        case Quest::Gathering:
            return "약초 3·정수 1을 모아 연금술 장터에서 영혼핵의 용도를 고르세요.";
        case Quest::ElixirPrepared:
            return "치료약을 게시판 또는 에린에게 전달하세요.";
        case Quest::FocusPrepared:
            return "인장을 I에서 장착하고, 에린에게 선택을 알리세요.";
        case Quest::Helped:
            return "치료 의뢰 완료. 장터에서 배운 흡혼 부적을 제작할 수 있습니다.";
        case Quest::Kept:
            return "자신의 힘을 택했습니다. 인장과 에린의 평가가 기록되었습니다.";
        }
        return "";
    }

    bool AcceptQuest(const std::string& id, const Quests::Access& access)
    {
        return m_Journal.Accept(id, access);
    }

    double StoreMaterial(unsigned kind, double amount)
    {
        if (kind >= m_Materials.size() || !std::isfinite(amount) || amount <= 0)
        {
            return 0;
        }
        const unsigned accepted = static_cast<unsigned>(
            (std::min)(std::floor(amount),
                       static_cast<double>(VillageTrade::Capacity(VillageTrade::Item::Herb) -
                                           m_Materials[kind])));
        m_Materials[kind] += accepted;
        m_Journal.Event(kind == 0 ? Quests::Goal::Herb : Quests::Goal::Essence, accepted);
        m_Dirty = m_Dirty || accepted != 0;
        return accepted;
    }

    bool CanSpendMaterial(unsigned kind, unsigned amount) const
    {
        return kind < m_Materials.size() && amount > 0 && m_Materials[kind] >= amount;
    }

    bool SpendMaterial(unsigned kind, unsigned amount)
    {
        if (!CanSpendMaterial(kind, amount))
        {
            return false;
        }
        m_Materials[kind] -= amount;
        m_Dirty = true;
        return true;
    }

    static const char* RecipeName(Recipe recipe)
    {
        switch (recipe)
        {
        case Recipe::QuestElixir:
            return "의뢰용 치료약 정제";
        case Recipe::QuestFocus:
            return "잿불 인장 제작";
        case Recipe::Tonic:
            return "회복 영약 제작";
        case Recipe::SpiritFocus:
            return "흡혼 부적 제작";
        }
        return "";
    }

    static const char* RecipeCost(Recipe recipe)
    {
        switch (recipe)
        {
        case Recipe::QuestElixir:
            return "약초 3·정수 1·단 하나의 의뢰 영혼핵을 사용합니다.";
        case Recipe::QuestFocus:
            return "약초 3·정수 1·단 하나의 의뢰 영혼핵을 사용합니다.";
        case Recipe::Tonic:
            return "약초 2·정수 1 → 회복 영약 1개";
        case Recipe::SpiritFocus:
            return "약초 3·정수 2 → 흡혼 부적 / 치료 의뢰 완료로 해금";
        }
        return "";
    }

    struct MaterialCost
    {
        unsigned herbs, essence;
    };

    static MaterialCost RecipeMaterials(Recipe recipe)
    {
        return {recipe == Recipe::Tonic ? 2u : 3u, recipe == Recipe::SpiritFocus ? 2u : 1u};
    }

    bool CanCraft(Recipe recipe) const
    {
        const auto cost = RecipeMaterials(recipe);
        if (Herbs() < cost.herbs || Essence() < cost.essence)
        {
            return false;
        }
        switch (recipe)
        {
        case Recipe::QuestElixir:
        case Recipe::QuestFocus:
            return QuestState() == Quest::Gathering;
        case Recipe::Tonic:
            return m_Tonics < VillageTrade::Capacity(VillageTrade::Item::Tonic);
        case Recipe::SpiritFocus:
            return QuestState() == Quest::Helped && !Owns(FocusKind::Spirit);
        }
        return false;
    }

    bool Craft(Recipe recipe)
    {
        if (!CanCraft(recipe))
        {
            return false;
        }
        if ((recipe == Recipe::QuestElixir || recipe == Recipe::QuestFocus) &&
            !m_Journal.PrepareChoice(QuestIds::Erin, recipe == Recipe::QuestElixir ? 1u : 2u))
        {
            return false;
        }
        const auto cost = RecipeMaterials(recipe);
        m_Materials[0] -= cost.herbs;
        m_Materials[1] -= cost.essence;
        switch (recipe)
        {
        case Recipe::QuestElixir:
            break;
        case Recipe::QuestFocus:
            m_Owned |= 1u << static_cast<unsigned>(FocusKind::Ash);
            break;
        case Recipe::Tonic:
            ++m_Tonics;
            m_Journal.Event(Quests::Goal::TonicMade);
            break;
        case Recipe::SpiritFocus:
            m_Owned |= 1u << static_cast<unsigned>(FocusKind::Spirit);
            break;
        }
        m_Dirty = true;
        return true;
    }

    bool CanClaimQuest(const std::string& id, const Quests::Access& access) const
    {
        return m_Journal.CanClaim(id, access) &&
               m_Journal.Reward(id).coins <= CoinLimit() - Coins();
    }

    bool ClaimQuest(const std::string& id, const Quests::Access& access, Quests::Reward& reward)
    {
        if (!CanClaimQuest(id, access))
        {
            return false;
        }
        const auto pending = m_Journal.Reward(id);
        if (!m_Journal.Claim(id, access))
        {
            return false;
        }
        m_Coins += pending.coins;
        reward = pending;
        m_Dirty = true;
        return true;
    }

    bool Equip(FocusKind focus)
    {
        if (!Owns(focus) || m_Build.focus == focus)
        {
            return false;
        }
        m_Build.focus = focus;
        m_Dirty = true;
        return true;
    }

    bool CanTrain(unsigned trait, int level) const
    {
        return trait <= 2 && FreePoints(level) > 0 && (trait != 1 || m_Build.vitality < 30);
    }

    bool Train(unsigned trait, int level)
    {
        if (!CanTrain(trait, level))
        {
            return false;
        }
        int* points[] = {&m_Build.power, &m_Build.vitality, &m_Build.spirit};
        ++*points[trait];
        m_Dirty = true;
        return true;
    }

    bool UseTonic()
    {
        if (!m_Tonics)
        {
            return false;
        }
        --m_Tonics;
        m_Dirty = true;
        return true;
    }

    bool TakeDirty()
    {
        const bool questDirty = m_Journal.TakeDirty();
        const bool dirty = m_Dirty || questDirty;
        m_Dirty = false;
        return dirty;
    }

    void Write(std::ostream& out) const
    {
        out << "RPG_PROGRESS_V3 " << Herbs() << ' ' << Essence() << ' ' << m_Tonics << ' '
            << m_Owned << ' ' << static_cast<int>(m_Build.focus) << ' ' << m_Build.power << ' '
            << m_Build.vitality << ' ' << m_Build.spirit << ' ' << Coins() << '\n';
        m_Journal.Write(out);
    }

    bool Read(std::istream& in, int level)
    {
        RpgProgress loaded;
        std::string marker;
        int quest = 0, focus = 0;
        if (!(in >> marker) || (marker != "RPG_PROGRESS_V1" && marker != "RPG_PROGRESS_V2" &&
                                marker != "RPG_PROGRESS_V3"))
        {
            return false;
        }
        if (marker != "RPG_PROGRESS_V3" && !(in >> quest))
        {
            return false;
        }
        if (!(in >> loaded.m_Materials[0] >> loaded.m_Materials[1] >> loaded.m_Tonics >>
              loaded.m_Owned >> focus >> loaded.m_Build.power >> loaded.m_Build.vitality >>
              loaded.m_Build.spirit) ||
            quest < 0 || quest > 5 || focus < 0 || focus > 2 ||
            loaded.Herbs() > VillageTrade::Capacity(VillageTrade::Item::Herb) ||
            loaded.Essence() > VillageTrade::Capacity(VillageTrade::Item::Essence) ||
            loaded.m_Tonics > VillageTrade::Capacity(VillageTrade::Item::Tonic) ||
            !(loaded.m_Owned & 1u) || loaded.m_Owned > 7 || loaded.m_Build.power < 0 ||
            loaded.m_Build.power > 49 || loaded.m_Build.vitality < 0 ||
            loaded.m_Build.vitality > 30 || loaded.m_Build.spirit < 0 ||
            loaded.m_Build.spirit > 49 || loaded.SpentPoints() > level - 1)
        {
            return false;
        }
        if (marker != "RPG_PROGRESS_V1" &&
            (!(in >> loaded.m_Coins) || loaded.m_Coins > CoinLimit()))
        {
            return false;
        }
        if (marker == "RPG_PROGRESS_V3")
        {
            if (!loaded.m_Journal.Read(in))
            {
                return false;
            }
        }
        else
        {
            loaded.m_Journal.ImportErin(quest);
        }
        loaded.m_Build.focus = static_cast<FocusKind>(focus);
        const bool ash =
            loaded.QuestState() == Quest::FocusPrepared || loaded.QuestState() == Quest::Kept;
        if (!loaded.Owns(loaded.m_Build.focus) || loaded.Owns(FocusKind::Ash) != ash ||
            (loaded.Owns(FocusKind::Spirit) && loaded.QuestState() != Quest::Helped))
        {
            return false;
        }
        *this = loaded;
        return true;
    }

private:

    QuestJournal m_Journal;
    RpgBuild m_Build;
    std::array<unsigned, 2> m_Materials{{0, 0}};
    unsigned m_Tonics = 0, m_Owned = 1, m_Coins = 0;
    bool m_Dirty = false;
};
