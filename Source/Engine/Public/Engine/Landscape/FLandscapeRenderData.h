/**
 * @file FLandscapeRenderData.h
 * @brief 지형 컴포넌트 하나를 그리는 데 필요한 CPU 정점 데이터입니다. 렌더러가 정점 버퍼로 올립니다.
 * @ingroup Engine
 */

#pragma once

#include "Core/Types.h"
#include "Core/Math/FVector.h"
#include "Core/Math/FVector2.h"
#include "CoreUObject/TObjectRef.h"

namespace Asset {
    class UTexture2D;
}

#include <cstdint>

namespace Engine {

    struct FLandscapeLayerTextures {
        // t20 SplatMap, t21~24 Albedo RGBA, t25~28 Normal RGBA.
        static constexpr size_t FirstNormal{5};
        static constexpr size_t SlotCount{FirstNormal + 4};
        Core::TStaticArray<CoreUObject::TObjectRef<Asset::UTexture2D>, SlotCount> mSlots{};
    };

    /**
     * @brief 위치, 노멀, 지형 전체의 UV를 담는 지형 정점입니다.
     * @details 언리얼은 칸 번호 4바이트(LandscapeRender.h:298)만 두고 높이·노멀을 정점 셰이더가 하이트맵 텍스처에서 읽습니다.
     *          우리는 높이·노멀을 CPU에서 계산해 넣습니다(단순화). 그래서 렌더·충돌·내비가 같은 S2 함수의 값을 씁니다.
     */
    struct FLandscapeVertex {
        /**
         * @brief 컴포넌트 로컬 위치입니다. X, Y는 0 ~ 64(칸), Z는 로컬 높이입니다. 월드로는 컴포넌트 변환이 옮깁니다.
         */
        FVector mPosition{};

        /**
         * @brief 로컬 정점 노멀입니다(FHeightmapData::GetGridNormal).
         */
        FVector mNormal{0.0f, 0.0f, 1.0f};

        /**
         * @brief 지형 전체에 0 ~ 1로 펼친 UV입니다. 스플랫맵(레이어 가중치) 한 장을 지형 전체에 씌울 때 씁니다.
         */
        FVector2 mSplatUV{};
    };

    /**
     * @brief 지형 컴포넌트 하나의 정점 목록입니다. 인덱스는 BuildLandscapeTriangles로 만든 목록을 모든 컴포넌트가 함께 씁니다.
     */
    struct FLandscapeRenderData {
        /**
         * @brief 한 변의 정점 수입니다. 칸 64개 + 1 = 65입니다.
         */
        Int32 mSizeVerts{};

        /**
         * @brief 이 컴포넌트가 전체 격자에서 시작하는 칸 X입니다. 예: 129×129 지형의 오른쪽 아래 컴포넌트는 64입니다.
         * @details 렌더러가 크랙 방지를 위해 이웃 컴포넌트(시작 칸 ± 64)를 찾을 때 씁니다.
         */
        Int32 mSectionBaseX{};

        /**
         * @brief 이 컴포넌트가 전체 격자에서 시작하는 칸 Y입니다.
         */
        Int32 mSectionBaseY{};

        /**
         * @brief 이 컴포넌트를 가진 지형 액터를 구분하는 값(액터 주소)입니다. 같은 값끼리만 이웃으로 봅니다. 주소로 접근하지는 않습니다.
         */
        std::uintptr_t mLandscapeKey{};

        /**
         * @brief mVertices[Y * mSizeVerts + X] 순서의 정점입니다. 예: 65 × 65 = 4,225개.
         */
        Core::TArray<Engine::FLandscapeVertex> mVertices;
    };

}
