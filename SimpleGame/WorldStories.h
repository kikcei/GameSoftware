#pragma once

#include <array>

// Stable identities shared by regional content, society and saved relationship edges.
namespace WorldStories
{
    constexpr int VillageCount = 7;
    constexpr int InitialPopulation = 50;
    constexpr int StreetY = -30;
    constexpr int CenterSpacing = 118;

    struct Story
    {
        const char* id;
        const char* title;
        const char* description;
        const char* giverName;
        const char* partnerName;
        const char* dispute;
        const char* resolution;
        int village;
        unsigned giver, partner;
    };

    inline const std::array<Story, VillageCount>& Catalog()
    {
        static const std::array<Story, VillageCount> stories{
            {{"region.ash.bridge", "잿빛 마을: 치료를 잇는 길",
              "에린과 길잡이의 말을 듣고 청동 상단 우체국까지 치료품 운송로를 확인하세요.",
              "약제사 에린", "길잡이 로웬",
              "치료품을 먼저 보낼지, 안전한 길을 먼저 찾을지 의견이 달라요.",
              "로웬이 운송로를 맡고 에린이 치료품을 준비하기로 했어요.", 0, 2, 3},
             {"region.bronze.assay", "청동 상단: 정수의 가치",
              "감정사와 장부 담당자의 말을 듣고 새 정수 두 개를 직접 채집·습득해 품질을 "
              "조사하세요.",
              "감정사 베른", "장부지기 세라",
              "정수의 가치를 품질로 정할지, 공급량으로 정할지 다투고 있어요.",
              "품질을 함께 확인하고 거래 기록을 공유하기로 했어요.", 1, 52, 53},
             {"region.moon.resonance", "달그늘 마을: 공명의 증거",
              "연구자와 기록자의 말을 듣고 스킬 한 종을 익혀 주술 연구의 공통 근거를 마련하세요.",
              "연구자 루아", "기록자 이안",
              "직접 느낀 공명과 기록된 증거 중 무엇을 믿을지 의견이 달라요.",
              "공명을 직접 살피고 그 결과를 함께 기록하기로 했어요.", 2, 102, 103},
             {"region.haven.remedy", "고요한 안식처: 나누는 회복",
              "돌봄지기와 보관 담당자의 말을 듣고 회복 영약 한 개를 직접 제작하세요.",
              "돌봄지기 미라", "보관지기 테오",
              "회복약을 바로 나눌지, 다음 위기를 위해 보관할지 다투고 있어요.",
              "회복약을 나누면서 공동 비축도 함께 준비하기로 했어요.", 3, 152, 153},
             {"region.reed.harvest", "갈대 마을: 다음 수확의 약속",
              "채집가와 정원사의 말을 듣고 새 약초 세 개를 직접 채집·습득해 수확 계획을 세우세요.",
              "채집가 소라", "정원사 다온",
              "지금 거둘 약초와 다음 수확을 위해 남길 약초를 두고 의견이 달라요.",
              "채집과 돌봄을 번갈아 맡는 공동 계획을 세웠어요.", 4, 202, 203},
             {"region.wharf.patrol", "붉은 나루: 길 위의 신뢰",
              "경비대원과 나루지기의 말을 듣고 일반 적 네 마리를 처치해 순찰 계획의 근거를 "
              "모으세요.",
              "경비대원 가온", "나루지기 린", "길목을 지킬지, 나루의 인원을 늘릴지 다투고 있어요.",
              "길목과 나루의 순찰 소식을 서로 전하기로 했어요.", 5, 252, 253},
             {"region.starlight.reunion", "별빛 마을: 다시 잇는 소식",
              "관측자와 전령의 말을 듣고 잿빛 마을 우체국을 다시 방문해 교류망의 출발점을 "
              "확인하세요.",
              "관측자 아라", "전령 노엘",
              "관측 결과를 더 기다릴지, 확인된 소식부터 전할지 의견이 달라요.",
              "확인된 기록을 먼저 전하고 새 관측을 덧붙이기로 했어요.", 6, 302, 303}}};
        return stories;
    }

    inline const Story* At(int village)
    {
        return village >= 0 && village < VillageCount ? &Catalog()[village] : nullptr;
    }

    inline const Story* ForResident(unsigned id)
    {
        for (const auto& story : Catalog())
        {
            if (id == story.giver || id == story.partner)
            {
                return &story;
            }
        }
        return nullptr;
    }

    inline double CenterX(int village)
    {
        return 8.0 + village * CenterSpacing;
    }

    inline double PostX(int village)
    {
        return CenterX(village) + 22;
    }
} // namespace WorldStories
