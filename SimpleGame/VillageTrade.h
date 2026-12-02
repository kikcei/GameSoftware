#pragma once

#include <array>

// Stable offer IDs and shared quote/status types. The economy supplies live transaction prices.
namespace VillageTrade
{
    constexpr unsigned MaxUnitPrice = 128;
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
        WalletFull,
        OutOfStock,
        MarketFull,
        PriceChanged,
        NotAtShop
    };

    struct Offer
    {
        Item item;
        bool buying;
    };

    struct Quote
    {
        int village = -1;
        unsigned offer = 0, quantity = 0, total = 0;
        unsigned stock = 0, capacity = 0, minimumPrice = 0, maximumPrice = 0;
        Status status = Status::InvalidRequest;
    };

    inline const std::array<Offer, 6>& Offers()
    {
        static const std::array<Offer, 6> offers{{{Item::Herb, true},
                                                  {Item::Essence, true},
                                                  {Item::Tonic, true},
                                                  {Item::Herb, false},
                                                  {Item::Essence, false},
                                                  {Item::Tonic, false}}};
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
        case Status::OutOfStock:
            return "마을 재고가 부족합니다. 수량을 줄이거나 다음 생산을 기다리세요.";
        case Status::MarketFull:
            return "마을 창고가 가득 찼습니다. 수량을 줄이거나 다른 마을에 판매하세요.";
        case Status::PriceChanged:
            return "시세 또는 거래 항목이 바뀌었습니다. 갱신된 총액을 확인한 뒤 다시 거래하세요.";
        case Status::NotAtShop:
            return "해당 마을의 장터 또는 우체국 교역 창구에 접근하세요.";
        default:
            return "거래 항목 또는 수량을 확인하세요.";
        }
    }
} // namespace VillageTrade
