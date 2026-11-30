#pragma once

#include <array>

// One shared catalogue for menu quotes and transaction validation. Prices are prototype values.
namespace VillageTrade
{
    enum class Item
    {
        Herb,
        Essence,
        Tonic
    };

    enum class Status
    {
        Ready,
        InvalidRequest,
        NotEnoughCoins,
        NotEnoughItems,
        InventoryFull,
        WalletFull
    };

    struct Offer
    {
        Item item;
        bool buying;
        unsigned unitPrice;
    };

    inline const std::array<Offer, 6>& Offers()
    {
        static const std::array<Offer, 6> offers{{{Item::Herb, true, 5},
                                                  {Item::Essence, true, 12},
                                                  {Item::Tonic, true, 30},
                                                  {Item::Herb, false, 2},
                                                  {Item::Essence, false, 5},
                                                  {Item::Tonic, false, 10}}};
        return offers;
    }

    inline const Offer* Find(unsigned index)
    {
        return index < Offers().size() ? &Offers()[index] : nullptr;
    }

    inline const std::array<unsigned, 3>& Quantities()
    {
        static const std::array<unsigned, 3> quantities{{1, 5, 10}};
        return quantities;
    }

    inline bool ValidQuantity(unsigned quantity)
    {
        for (const unsigned allowed : Quantities())
        {
            if (quantity == allowed)
            {
                return true;
            }
        }
        return false;
    }

    inline const char* Name(Item item)
    {
        switch (item)
        {
        case Item::Herb:
            return "약초";
        case Item::Essence:
            return "정수";
        case Item::Tonic:
            return "회복 영약";
        }
        return "";
    }

    inline unsigned Capacity(Item item)
    {
        return item == Item::Tonic ? 99u : 9999u;
    }

    inline const char* Message(Status status)
    {
        switch (status)
        {
        case Status::Ready:
            return "거래 가능합니다.";
        case Status::NotEnoughCoins:
            return "동전이 부족합니다.";
        case Status::NotEnoughItems:
            return "판매할 수량이 부족합니다.";
        case Status::InventoryFull:
            return "구매 후 보유 한도를 넘습니다. 수량을 줄이세요.";
        case Status::WalletFull:
            return "판매 후 동전 한도를 넘습니다. 먼저 동전을 사용하세요.";
        default:
            return "거래 항목 또는 수량을 확인하세요.";
        }
    }
} // namespace VillageTrade
