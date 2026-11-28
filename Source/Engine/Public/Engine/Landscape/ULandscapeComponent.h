/**
 * @file ULandscapeComponent.h
 * @brief 지형을 64×64칸 단위로 나눈 컴포넌트 하나입니다. 컬링·LOD·그리기 단위입니다.
 * @ingroup Engine
 */

#pragma once

#include "Core/ReflectionMacros.h"
#include "Core/Math/FBox.h"
#include "Engine/Component/UPrimitiveComponent.h"

#include <memory>

#include "ULandscapeComponent.generated.h"

namespace Engine {

    struct FHeightmapData;
    struct FLandscapeRenderData;

    /**
     * @brief 지형의 64×64칸 한 덩어리입니다. 언리얼 ULandscapeComponent와 같은 역할입니다.
     * @details 컴포넌트마다 자기 위치를 가집니다. 위치 = 지형 루트 변환 × 시작 칸만큼 이동(언리얼 LandscapeEdit.cpp:147 SetRelativeLocation(SectionBase)).
     *          그래서 컴포넌트 안에서는 항상 로컬 0 ~ 64칸이고, 경계 상자도 그 범위에 이 덩어리의 최소·최대 높이를 붙여 만듭니다.
     *          예: 129×129 지형의 오른쪽 아래 컴포넌트는 시작 칸 (64, 0), 액터 위치 (100, 0, 0)·스케일 1이면 컴포넌트 위치 (164, 0, 0)입니다.
     * @ingroup Engine
     */
    UCLASS()
    class ULandscapeComponent final : public Engine::UPrimitiveComponent {
        GENERATED_BODY()

    public:
        /**
         * @brief 컴포넌트 한 변의 칸 수입니다. 정점은 한 변에 65개입니다.
         */
        static constexpr Int32 ComponentSizeQuads{64};

    public:
        /**
         * @brief 시작 칸 (0, 0)으로 시작합니다.
         */
        ULandscapeComponent();

        /**
         * @brief 컴포넌트를 정리합니다.
         */
        ~ULandscapeComponent() override;

    public:
        /**
         * @brief 기본 프리미티브 종류입니다. 지형은 전용 데이터(mLandscape)로 그리므로 이 값은 쓰지 않습니다.
         * @return Plane입니다.
         */
        Engine::EPrimitiveType GetPrimitiveType() const override;

        /**
         * @brief 정점이 있으면 그립니다. 렌더러는 mLandscape가 있는 프리미티브를 기본 메시 대신 지형 정점으로 그립니다(FMeshPass::BuildCommands).
         * @return 정점 데이터가 있으면 true입니다.
         */
        bool ShouldCreateRenderState() const override;

        /**
         * @brief 로컬 경계 상자를 이 컴포넌트의 월드 변환으로 옮깁니다(언리얼 Landscape.cpp:2304 CalcBounds와 같음).
         * @return 월드 공간의 축 정렬 경계 상자입니다.
         */
        FBox GetWorldBounds() const override;

        /**
         * @brief 기본 프록시에 지형 정점을 붙입니다(UParticleSystemComponent::CreateSceneProxy가 mParticles를 붙이는 것과 같음).
         * @return mLandscape가 채워진 프록시입니다.
         */
        Engine::FPrimitiveSceneProxy CreateSceneProxy() const override;

        /**
         * @brief 지형 전체에서 이 컴포넌트가 시작하는 칸 X입니다. 예: 오른쪽 덩어리면 64입니다.
         */
        Int32 GetSectionBaseX() const;

        /**
         * @brief 지형 전체에서 이 컴포넌트가 시작하는 칸 Y입니다.
         */
        Int32 GetSectionBaseY() const;

        /**
         * @brief 시작 칸을 정합니다. 위치는 ALandscape가 함께 맞춥니다.
         * @param[in] X 시작 칸 X입니다. 64의 배수여야 합니다.
         * @param[in] Y 시작 칸 Y입니다. 64의 배수여야 합니다.
         */
        void SetSectionBase(Int32 X, Int32 Y);

        /**
         * @brief 하이트맵에서 이 덩어리(정점 65×65)의 정점과 로컬 경계 상자(언리얼 CachedLocalBox)를 다시 만듭니다.
         * @details 하이트맵이 바뀔 때만 부릅니다. 액터를 옮기면 정점은 그대로이고 행렬만 바뀝니다.
         * @param[in] Heightmap 지형 전체 하이트맵입니다.
         */
        void UpdateFromHeightmap(const Engine::FHeightmapData& Heightmap);

        /**
         * @brief 마지막으로 만든 정점 데이터입니다. 이 덩어리가 하이트맵 밖이면 정점이 비어 있습니다.
         */
        const std::shared_ptr<const Engine::FLandscapeRenderData>& GetRenderData() const;

        /**
         * @brief 로컬 경계 상자입니다. X, Y는 0 ~ 64, Z는 이 덩어리의 최소 ~ 최대 로컬 높이입니다.
         */
        const FBox& GetCachedLocalBox() const;

    private:
        /**
         * @brief 월드에 등록될 때 지형의 하이트맵을 Content 파일에서 읽게 하고 경계 상자를 갱신합니다(UMeshComponent::OnRegister → ResolveMesh와 같은 방식).
         */
        void OnRegister() override;

    private:
        /**
         * @brief 시작 칸 X입니다(언리얼 SectionBaseX).
         */
        UPROPERTY(Serialize)
        Int32 mSectionBaseX{};

        /**
         * @brief 시작 칸 Y입니다(언리얼 SectionBaseY).
         */
        UPROPERTY(Serialize)
        Int32 mSectionBaseY{};

        /**
         * @brief 렌더러로 넘길 정점입니다. 하이트맵에서 다시 만들 수 있어 저장하지 않습니다.
         */
        std::shared_ptr<const Engine::FLandscapeRenderData> mRenderData{};

        /**
         * @brief 로컬 경계 상자입니다. 하이트맵에서 다시 만들 수 있어 저장하지 않습니다.
         */
        FBox mCachedLocalBox{FVector{0.0f, 0.0f, 0.0f}, FVector{static_cast<float>(ComponentSizeQuads), static_cast<float>(ComponentSizeQuads), 0.0f}};
    };

}
