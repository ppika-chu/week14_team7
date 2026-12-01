/**
 * @file ALandscape.h
 * @brief 하이트맵 하나로 지형 전체를 나타내는 액터입니다.
 * @ingroup Engine
 */

#pragma once

#include "Core/ReflectionMacros.h"
#include "Core/Math/FVector.h"
#include "Engine/AActor.h"

#include <memory>
#include <optional>

#include "ALandscape.generated.h"

struct FRay;

namespace Engine {

    struct FHeightmapData;
    struct FHitResult;
    struct FLandscapeLayerTextures;

    USTRUCT()
    struct FLandscapeTexturePaths {
        GENERATED_BODY()

        UPROPERTY(Edit, Serialize, Meta = (AssetType = "Texture"))
        Core::FString mSplatMap{};
        UPROPERTY(Edit, Serialize, Meta = (AssetType = "Texture"))
        Core::FString mR{};
        UPROPERTY(Edit, Serialize, Meta = (AssetType = "Texture"))
        Core::FString mG{};
        UPROPERTY(Edit, Serialize, Meta = (AssetType = "Texture"))
        Core::FString mB{};
        UPROPERTY(Edit, Serialize, Meta = (AssetType = "Texture"))
        Core::FString mA{};

        UPROPERTY(Edit, Serialize, Meta = (AssetType = "Texture"))
        Core::FString mNormalR{};
        UPROPERTY(Edit, Serialize, Meta = (AssetType = "Texture"))
        Core::FString mNormalG{};
        UPROPERTY(Edit, Serialize, Meta = (AssetType = "Texture"))
        Core::FString mNormalB{};
        UPROPERTY(Edit, Serialize, Meta = (AssetType = "Texture"))
        Core::FString mNormalA{};

        bool operator==(const FLandscapeTexturePaths&) const = default;
    };

    /** @brief 각 레이어의 텍스처 한 장이 차지하는 월드 길이(m)입니다. */
    USTRUCT()
    struct FLandscapeTileSizes {
        GENERATED_BODY()

        UPROPERTY(Edit, Serialize)
        float mR{1.0f};
        UPROPERTY(Edit, Serialize)
        float mG{1.0f};
        UPROPERTY(Edit, Serialize)
        float mB{1.0f};
        UPROPERTY(Edit, Serialize)
        float mA{1.0f};

        bool operator==(const FLandscapeTileSizes&) const = default;
    };

    /**
     * @brief 하이트맵 파일 경로를 씬에 저장하고, 읽은 높이 데이터 한 벌을 소유하는 지형 액터입니다.
     * @details 크기는 언리얼처럼 루트 컴포넌트 스케일로만 정합니다. 스케일 X, Y = 샘플 간격(m), 스케일 Z = 높이 배율입니다.
     *          예: 스케일 (1, 1, 1)이면 간격 1m, 높이 폭 약 512m(−256 ~ +256m).
     *          씬에는 높이 값 대신 파일 경로만 저장합니다(UStaticMeshComponent::mMeshPath와 같은 방식).
     *          언리얼은 높이를 레벨 안에 저장하므로 이 부분은 단순화입니다.
     *          경로가 비었거나 읽기에 실패하면 MakeTestHeightmap()의 129×129 사인파 지형을 씁니다.
     * @ingroup Engine
     */
    UCLASS()
    class ALandscape final : public Engine::AActor {
        GENERATED_BODY()

    public:
        /**
         * @brief 경로 없이 테스트 하이트맵으로 시작합니다.
         */
        ALandscape();

        /**
         * @brief 소유한 하이트맵을 정리합니다.
         */
        ~ALandscape() override;

    public:
        /**
         * @brief 크기(스케일)를 담을 루트 씬 컴포넌트를 만듭니다. 언리얼 ALandscapeProxy의 RootComponent, 엔진의 ALevelSequenceActor와 같습니다.
         * @return 컴포넌트를 추가했으면 true입니다.
         */
        bool InitializeDefaultComponents() override;

        /**
         * @brief 저장된 하이트맵 경로입니다.
         * @return Content 기준 경로이며 비어 있으면 테스트 하이트맵을 씁니다.
         */
        const Core::FString& GetHeightmapPath() const;

        /**
         * @brief 하이트맵 경로를 바꾸고 월드에 있으면 바로 다시 읽습니다.
         * @param[in] Path Content 기준 .png, .r16, .raw 경로이거나 빈 문자열입니다.
         * @return 경로 형식이 올바르면 true입니다. 파일 읽기 실패는 경고 후 테스트 하이트맵으로 대체하므로 true입니다.
         */
        bool SetHeightmapPath(const Core::FString& Path);

        /**
         * @brief Raw 0 ~ 65535가 차지하는 월드 높이 폭(m)입니다. 따로 저장하지 않고 스케일 Z에서 계산합니다.
         * @return 약 512 × 스케일 Z입니다. 예: 스케일 Z 0.0156 → 약 8m(−4 ~ +4m).
         */
        float GetHeightRange() const;

        /**
         * @brief 원하는 높이 폭(m)을 받아 스케일 Z로 바꿔 넣습니다. 예: 8 → 스케일 Z = 8 / 512 ≈ 0.0156.
         * @param[in] HeightRange 0보다 큰 유한값(m)입니다.
         * @return 값이 올바르고 루트 컴포넌트가 있으면 true입니다.
         */
        bool SetHeightRange(float HeightRange);

        const FLandscapeTileSizes& GetTileSizes() const;
        bool SetTileSizes(const FLandscapeTileSizes& Sizes);
        const FLandscapeTexturePaths& GetLayerTextures() const;
        bool SetLayerTextures(const FLandscapeTexturePaths& Paths);
        const std::shared_ptr<const FLandscapeLayerTextures>& GetResolvedLayerTextures() const;

        /**
         * @brief 저장된 경로에서 하이트맵을 다시 읽습니다. 실패하면 경고를 남기고 테스트 하이트맵을 씁니다.
         * @details 경로를 실제 파일 위치로 바꾸려면 월드의 에셋 관리자가 필요해서, 월드가 없으면 테스트 하이트맵만 만듭니다.
         *          읽은 뒤 기존 컴포넌트의 경계 상자를 갱신합니다.
         */
        void ResolveHeightmap();

        /**
         * @brief 월드의 에셋 관리자로 아직 읽지 않았으면 한 번 읽습니다. ULandscapeComponent::OnRegister가 부릅니다.
         * @details 컴포넌트 4개가 차례로 등록되어도 파일은 한 번만 읽습니다(UMeshComponent::OnRegister → ResolveMesh와 같은 시점).
         *          등록 도중에는 컴포넌트 목록을 바꿀 수 없어, 저장된 컴포넌트 수가 하이트맵과 다르면 경고만 남깁니다.
         */
        void EnsureHeightmapResolved();

        /**
         * @brief 지형·충돌·내비가 함께 읽는 높이 데이터입니다.
         * @return 항상 유효한 데이터입니다.
         */
        const std::shared_ptr<Engine::FHeightmapData>& GetHeightmap() const;

        /**
         * @brief 월드 위치 바로 아래(위)의 지형 높이를 구합니다.
         * @details 언리얼 ALandscapeProxy::GetHeightAtLocation(LandscapeCollision.cpp:2708)처럼
         *          월드 → 액터 로컬로 되돌려 칸을 찾고, 찾은 로컬 점을 다시 월드로 옮깁니다.
         * @param[in] WorldLocation 월드 위치(m)입니다. Z는 무시합니다.
         * @return 월드 Z(m)입니다. 지형 범위 밖이면 nullopt입니다.
         */
        std::optional<float> GetHeightAtLocation(const FVector& WorldLocation) const;

        /**
         * @brief 월드 위치의 바닥 노멀(월드 방향)을 구합니다. 이동의 경사 판정용입니다.
         * @details 노멀은 위치가 아니라 방향이라 스케일을 나눠 준 뒤 회전만 적용합니다(늘린 축 쪽으로 노멀이 눕지 않게).
         * @param[in] WorldLocation 월드 위치(m)입니다. Z는 무시합니다.
         * @return 길이 1인 월드 노멀입니다. 지형 범위 밖이면 nullopt입니다.
         */
        std::optional<FVector> GetNormalAtLocation(const FVector& WorldLocation) const;

        /**
         * @brief 월드 광선이 이 지형에 처음 닿는 점을 찾습니다(언리얼 지형 높이필드 라인 트레이스와 같은 순서).
         * @details 조각(ULandscapeComponent) 상자로 후보를 고르고, 가까운 조각부터 그 안의 칸만 FHeightmapData::RaycastCells로 검사합니다.
         *          렌더 메시와 같은 삼각형이라 보이는 표면과 정확히 일치합니다.
         * @param[in] WorldRay 월드 광선입니다. 방향은 정규화하지 않아도 됩니다.
         * @param[in] MaxDistance 검사할 최대 거리(m)입니다.
         * @param[out] OutHit 닿으면 위치·거리·면 노멀·액터·조각을 채웁니다. 닿지 않으면 바꾸지 않습니다.
         * @return 닿으면 true입니다.
         */
        bool Raycast(const FRay& WorldRay, float MaxDistance, Engine::FHitResult& OutHit) const;

    private:
        /**
         * @brief 하이트맵이 실제 내용(경로가 비었거나 Content 파일을 읽음)인지입니다. 월드 없이 만든 임시 테스트 지형이면 false입니다.
         */
        bool IsHeightmapFinal() const;

        /**
         * @brief 하이트맵 크기에 맞게 렌더·충돌 컴포넌트를 맞춥니다. 같은 시작 칸의 기존 컴포넌트는 다시 쓰고, 없는 칸만 새로 만들고, 남는 것은 지웁니다.
         * @details 컴포넌트 수 = (가로 − 1) / 64 × (세로 − 1) / 64. 예: 129×129 → 2×2 = 4개.
         *          컴포넌트 위치 = 시작 칸만큼 이동 × 루트 변환(언리얼 SetRelativeLocation(SectionBase)).
         *          루트가 없거나 하이트맵이 임시(IsHeightmapFinal false)면 아무것도 하지 않습니다. 씬을 열 때는 저장된 컴포넌트를 그대로 씁니다.
         */
        void RebuildComponents();

        /**
         * @brief 하이트맵 크기에 맞는 컴포넌트 수입니다.
         */
        Int32 GetExpectedComponentCount() const;

        void ResolveLayerTextures();
        void MarkLandscapeMaterialDirty();

        /**
         * @brief 하이트맵 파일의 Content 기준 경로입니다. 비어 있으면 테스트 하이트맵을 씁니다.
         * @details 디테일 패널은 텍스처 선택 칸으로 그립니다(USkyDomeComponent의 Panorama와 같은 Meta). 선택한 텍스처 에셋(xxx.png.masset)은 Setter가 원본 xxx.png로 바꿔 저장합니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Landscape", Name = "Heightmap", Meta = (AssetType = "Texture"), Getter = GetHeightmapPath, Setter = SetHeightmapPath)
        Core::FString mHeightmapPath{};

        /**
         * @brief 디테일 패널에 높이 폭(m)을 보여 주고 입력받는 자리입니다. 값은 Getter·Setter가 스케일 Z로 읽고 쓰므로 이 멤버는 쓰지 않으며 저장하지 않습니다.
         */
        UPROPERTY(Edit, Category = "Landscape", Name = "HeightRange", Getter = GetHeightRange, Setter = SetHeightRange)
        float mHeightRangeView{};

        UPROPERTY(Edit, Serialize, Category = "Landscape", Name = "LayerTextures", Getter = GetLayerTextures, Setter = SetLayerTextures)
        Engine::FLandscapeTexturePaths mLayerTextures{};

        std::shared_ptr<const FLandscapeLayerTextures> mResolvedLayerTextures{};

        UPROPERTY(Edit, Serialize, Category = "Landscape", Name = "TileSizeMeters", Getter = GetTileSizes, Setter = SetTileSizes)
        Engine::FLandscapeTileSizes mTileSizes{};

        /**
         * @brief 읽은 높이 데이터 한 벌입니다. 렌더·충돌·내비가 같은 데이터를 공유하도록 shared_ptr로 둡니다.
         */
        std::shared_ptr<Engine::FHeightmapData> mHeightmap;

        /**
         * @brief 마지막 ResolveHeightmap이 월드의 에셋 관리자를 쓸 수 있었는지입니다.
         */
        bool mResolvedWithAssets{};
    };

}
