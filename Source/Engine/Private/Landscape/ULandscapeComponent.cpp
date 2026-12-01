/**
 * @file ULandscapeComponent.cpp
 * @brief 지형을 64×64칸 단위로 나눈 컴포넌트 하나입니다.
 * @ingroup Engine
 */

#include "Engine/Landscape/ULandscapeComponent.h"
#include "Engine/Landscape/ALandscape.h"
#include "Engine/Landscape/FHeightmapData.h"
#include "Engine/Landscape/FLandscapeRenderData.h"
#include "Engine/FPrimitiveSceneProxy.h"
#include "Engine/EPrimitiveType.h"
#include "CoreUObject/Reflection/Cast.h"

#include <algorithm>
#include <limits>
#include <utility>

namespace Engine {

    Engine::ULandscapeComponent::ULandscapeComponent() = default;

    Engine::ULandscapeComponent::~ULandscapeComponent() = default;

    Engine::EPrimitiveType Engine::ULandscapeComponent::GetPrimitiveType() const {
        return Engine::EPrimitiveType::Plane;
    }

    bool Engine::ULandscapeComponent::ShouldCreateRenderState() const {
        return mRenderData != nullptr && !mRenderData->mVertices.empty();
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
     * @brief 기본 프록시(변환, 경계, 그림자 설정)에 정점만 붙입니다.
     */
    Engine::FPrimitiveSceneProxy Engine::ULandscapeComponent::CreateSceneProxy() const {
        Engine::FPrimitiveSceneProxy Proxy{Engine::UPrimitiveComponent::CreateSceneProxy()};
        Proxy.mLandscape = mRenderData;
        if (const auto* Landscape{CoreUObject::Cast<ALandscape>(GetOwner())}) {
            const auto& Sizes{Landscape->GetTileSizes()};
            Proxy.mLandscapeTileSizes = {Sizes.mR, Sizes.mG, Sizes.mB, Sizes.mA};
            Proxy.mLandscapeTextures = Landscape->GetResolvedLayerTextures();
        }

        return Proxy;
    }

    /**
     * @brief 이 덩어리는 전체 격자의 X = 시작 칸 ~ 시작 칸 + 64, Y도 같은 범위입니다(경계 정점은 이웃 덩어리와 공유).
     * @details 예: 129×129의 컴포넌트 (64, 0)에서 정점 (1, 0)은 전체 격자 (65, 0)의 높이·노멀을 쓰고, 위치는 로컬 (1, 0, 높이), UV는 (65/128, 0)입니다.
     */
    void Engine::ULandscapeComponent::UpdateFromHeightmap(const Engine::FHeightmapData& Heightmap) {
        constexpr Int32 SizeVerts{ComponentSizeQuads + 1};
        auto Data{std::make_shared<Engine::FLandscapeRenderData>()};
        Data->mSizeVerts = SizeVerts;
        Data->mSectionBaseX = mSectionBaseX;
        Data->mSectionBaseY = mSectionBaseY;
        Data->mLandscapeKey = reinterpret_cast<std::uintptr_t>(GetOwner());

        const bool Inside{mSectionBaseX >= 0 && mSectionBaseY >= 0 && mSectionBaseX + ComponentSizeQuads < Heightmap.mWidth && mSectionBaseY + ComponentSizeQuads < Heightmap.mHeight};
        float MinHeight{};
        float MaxHeight{};

        // 하이트맵 범위 밖(크기가 바뀌어 남은 컴포넌트)이면 정점 없이 평평한 상자로 둡니다.
        if (Inside) {
            MinHeight = std::numeric_limits<float>::max();
            MaxHeight = std::numeric_limits<float>::lowest();

            const auto MaxU{static_cast<float>(Heightmap.mWidth - 1)};
            const auto MaxV{static_cast<float>(Heightmap.mHeight - 1)};
            Data->mVertices.resize(static_cast<Index_t>(SizeVerts) * static_cast<Index_t>(SizeVerts));

            for (Int32 Y{}; Y < SizeVerts; ++Y) {
                for (Int32 X{}; X < SizeVerts; ++X) {
                    const Int32 GridX{mSectionBaseX + X};
                    const Int32 GridY{mSectionBaseY + Y};
                    const float Height{Heightmap.GetGridHeight(GridX, GridY)};

                    Engine::FLandscapeVertex& Vertex{Data->mVertices[static_cast<Index_t>(Y) * SizeVerts + static_cast<Index_t>(X)]};
                    Vertex.mPosition = FVector{static_cast<float>(X), static_cast<float>(Y), Height};
                    Vertex.mNormal = Heightmap.GetGridNormal(GridX, GridY);
                    Vertex.mSplatUV = FVector2{static_cast<float>(GridX) / MaxU, static_cast<float>(GridY) / MaxV};

                    MinHeight = std::min(MinHeight, Height);
                    MaxHeight = std::max(MaxHeight, Height);
                }
            }
        }

        const auto Size{static_cast<float>(ComponentSizeQuads)};
        mCachedLocalBox = FBox{FVector{0.0f, 0.0f, MinHeight}, FVector{Size, Size, MaxHeight}};
        mRenderData = std::move(Data);

        MarkRenderStateDirty();
    }

    const std::shared_ptr<const Engine::FLandscapeRenderData>& Engine::ULandscapeComponent::GetRenderData() const {
        return mRenderData;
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
            UpdateFromHeightmap(*Landscape->GetHeightmap());
        }
    }

}
