/**
 * @file ULandscapeComponent.cpp
 * @brief 지형을 64×64칸 단위로 나눈 컴포넌트 하나입니다.
 * @ingroup Engine
 */

#include "Engine/Landscape/ULandscapeComponent.h"
#include "Engine/Landscape/ALandscape.h"
#include "Engine/Landscape/FHeightmapData.h"
#include "Engine/EPrimitiveType.h"
#include "CoreUObject/Reflection/Cast.h"

#include <algorithm>
#include <limits>

namespace Engine {

    Engine::ULandscapeComponent::ULandscapeComponent() = default;

    Engine::ULandscapeComponent::~ULandscapeComponent() = default;

    Engine::EPrimitiveType Engine::ULandscapeComponent::GetPrimitiveType() const {
        return Engine::EPrimitiveType::Plane;
    }

    bool Engine::ULandscapeComponent::ShouldCreateRenderState() const {
        return false;
    }

    /**
     * @brief 예: 로컬 상자 (0, 0, −4) ~ (64, 64, 4), 컴포넌트 위치 (164, 0, 0)·스케일 1 → 월드 (164, 0, −4) ~ (228, 64, 4).
     */
    FBox Engine::ULandscapeComponent::GetWorldBounds() const {
        return mCachedLocalBox.Transformed(GetWorldMatrix());
    }

    Int32 Engine::ULandscapeComponent::GetSectionBaseX() const {
        return mSectionBaseX;
    }

    Int32 Engine::ULandscapeComponent::GetSectionBaseY() const {
        return mSectionBaseY;
    }

    void Engine::ULandscapeComponent::SetSectionBase(Int32 X, Int32 Y) {
        mSectionBaseX = X;
        mSectionBaseY = Y;
    }

    /**
     * @brief 이 덩어리는 전체 격자의 X = 시작 칸 ~ 시작 칸 + 64, Y도 같은 범위입니다(경계 정점은 이웃 덩어리와 공유).
     */
    void Engine::ULandscapeComponent::UpdateCachedLocalBox(const Engine::FHeightmapData& Heightmap) {
        const Int32 EndX{std::min(mSectionBaseX + ComponentSizeQuads, Heightmap.mWidth - 1)};
        const Int32 EndY{std::min(mSectionBaseY + ComponentSizeQuads, Heightmap.mHeight - 1)};
        float MinHeight{std::numeric_limits<float>::max()};
        float MaxHeight{std::numeric_limits<float>::lowest()};

        for (Int32 Y{mSectionBaseY}; Y <= EndY; ++Y) {
            for (Int32 X{mSectionBaseX}; X <= EndX; ++X) {
                const float Height{Heightmap.GetGridHeight(X, Y)};
                MinHeight = std::min(MinHeight, Height);
                MaxHeight = std::max(MaxHeight, Height);
            }
        }

        // 하이트맵 범위 밖(크기가 바뀌어 남은 컴포넌트)이면 평평한 상자로 둡니다.
        if (MinHeight > MaxHeight) {
            MinHeight = 0.0f;
            MaxHeight = 0.0f;
        }

        const auto Size{static_cast<float>(ComponentSizeQuads)};
        mCachedLocalBox = FBox{FVector{0.0f, 0.0f, MinHeight}, FVector{Size, Size, MaxHeight}};
    }

    const FBox& Engine::ULandscapeComponent::GetCachedLocalBox() const {
        return mCachedLocalBox;
    }

    /**
     * @brief 부모의 OnRegister는 비어 있고 private이라 부르지 않습니다(UMeshComponent::OnRegister도 같음).
     */
    void Engine::ULandscapeComponent::OnRegister() {
        if (auto* Landscape{CoreUObject::Cast<Engine::ALandscape>(GetOwner())}; Landscape != nullptr) {
            Landscape->EnsureHeightmapResolved();
            UpdateCachedLocalBox(*Landscape->GetHeightmap());
        }
    }

}
