/**
 * @file ALandscape.cpp
 * @brief 하이트맵 하나로 지형 전체를 나타내는 액터입니다.
 * @ingroup Engine
 */

#include "Engine/Landscape/ALandscape.h"
#include "Engine/Landscape/FHeightmapData.h"
#include "Core/FilePath.h"
#include "Core/Base/ErrorHandler.h"
#include "Core/Math/FTransform.h"
#include "Asset/FAssetManager.h"
#include "Engine/UWorld.h"
#include "Engine/Component/USceneComponent.h"
#include "CoreUObject/Reflection/NewObject.h"
#include "CoreUObject/Reflection/Cast.h"
#include "Engine/Landscape/ULandscapeComponent.h"
#include "Engine/Landscape/ULandscapeHeightfieldCollisionComponent.h"

#include <cmath>
#include <format>
#include <utility>

namespace Engine {

    namespace {
        /**
         * @brief 하이트맵으로 읽을 수 있는 확장자인지 확인합니다.
         * @param[in] Path 확인할 경로입니다.
         * @return .png, .r16, .raw이면 true입니다.
         */
        bool IsHeightmapExtension(const std::filesystem::path& Path) {
            const std::wstring Extension{Core::FilePath::ToLowerExtension(Path)};

            return Extension == L".png" || Extension == L".r16" || Extension == L".raw";
        }
    }

    /**
     * @brief 경로 없이 테스트 하이트맵으로 시작합니다.
     */
    Engine::ALandscape::ALandscape() {
        ResolveHeightmap();
    }

    /**
     * @brief 소유한 하이트맵을 정리합니다.
     */
    Engine::ALandscape::~ALandscape() = default;

    /**
     * @brief 스케일을 담을 루트를 만듭니다. ALevelSequenceActor::InitializeDefaultComponents와 같은 방식입니다.
     */
    bool Engine::ALandscape::InitializeDefaultComponents() {
        if (!GetComponents().empty()) {
            return false;
        }

        auto Root{CoreUObject::NewObject<Engine::USceneComponent>()};
        Root->SetName("Root");

        if (!AddComponent(std::move(Root))) {
            return false;
        }

        RebuildComponents();

        return true;
    }

    const Core::FString& Engine::ALandscape::GetHeightmapPath() const {
        return mHeightmapPath;
    }

    /**
     * @brief 하이트맵 경로를 바꾸고 다시 읽습니다. 형식 검사는 UStaticMeshComponent::SetMeshPath와 같습니다.
     * @details 텍스처 선택 칸이 돌려준 에셋 경로는 원본으로 바꿉니다. 예: "Terrain/Hallasan129.png.masset" → "Terrain/Hallasan129.png".
     *          가져온 텍스처는 8bit일 수 있어, 높이는 항상 원본 PNG(16bit)에서 읽습니다.
     */
    bool Engine::ALandscape::SetHeightmapPath(const Core::FString& InPath) {
        if (InPath.find('\0') != Core::FString::npos) {
            return false;
        }

        Core::FString Path{InPath};

        if (Core::FilePath::ToLowerExtension(Core::FilePath::FromUtf8(Path)) == L".masset") {
            Path.resize(Path.size() - 7);
        }

        const std::filesystem::path FilePath{Core::FilePath::FromUtf8(Path)};

        if (!Path.empty() && (Core::FilePath::GetContentMount(FilePath) == Core::FilePath::EContentMount::Invalid || !IsHeightmapExtension(FilePath))) {
            return false;
        }

        // 같은 경로를 다시 넣으면(씬 열기 포함) 저장된 컴포넌트를 그대로 둡니다(UStaticMeshComponent::SetMeshPath와 같은 검사).
        if (mHeightmapPath == Path && IsHeightmapFinal()) {
            return true;
        }

        mHeightmapPath = Path;

        ResolveHeightmap();
        RebuildComponents();

        return true;
    }

    /**
     * @brief 예: 스케일 Z 1 → 65535 / 128 ≈ 512m, 스케일 Z 0.0156 → 약 8m.
     */
    float Engine::ALandscape::GetHeightRange() const {
        return Engine::FHeightmapData::LocalHeightSpan * GetActorTransform().mScale.z;
    }

    /**
     * @brief 예: 8m 입력 → 스케일 Z = 8 / 512 ≈ 0.0156. 저장되는 값은 스케일 Z 하나입니다.
     * @details PIE 복제는 이 값도 복사하는데, 그때는 루트 컴포넌트가 아직 연결되지 않았습니다.
     *          스케일 Z는 루트 컴포넌트의 변환으로 따로 복사되므로, 루트가 없으면 아무것도 하지 않고 성공으로 둡니다.
     */
    bool Engine::ALandscape::SetHeightRange(float HeightRange) {
        if (!std::isfinite(HeightRange) || HeightRange <= 0.0f) {
            return false;
        }

        if (GetRootComponent() == nullptr) {
            return true;
        }

        FTransform Transform{GetActorTransform()};
        Transform.mScale.z = HeightRange / Engine::FHeightmapData::LocalHeightSpan;

        return SetActorTransform(Transform);
    }

    /**
     * @brief 경로를 Content 폴더 기준 실제 파일로 바꿔 읽고, 실패하면 경고 후 테스트 하이트맵으로 대체합니다.
     */
    void Engine::ALandscape::ResolveHeightmap() {
        auto Data{std::make_shared<Engine::FHeightmapData>(Engine::MakeTestHeightmap())};
        const Asset::FAssetManager* Assets{GetWorld() != nullptr ? GetWorld()->GetAssets() : nullptr};

        if (!mHeightmapPath.empty() && Assets != nullptr) {
            std::filesystem::path Relative{};
            const auto Mount{Core::FilePath::GetContentMount(Core::FilePath::FromUtf8(mHeightmapPath), &Relative)};
            const auto& Root{Mount == Core::FilePath::EContentMount::Engine ? Assets->GetEngineContentRoot() : Assets->GetContentRoot()};
            const std::filesystem::path FullPath{Root / Relative};

            Engine::FHeightmapData Loaded{};
            Core::FString Error{};
            const bool Png{Core::FilePath::ToLowerExtension(FullPath) == L".png"};

            if (Png ? Engine::LoadHeightmapPng(FullPath, Loaded, Error) : Engine::LoadHeightmapRaw(FullPath, Loaded, Error)) {
                *Data = std::move(Loaded);
            } else {
                Core::ErrorHandler::Report("Landscape", "Cannot load heightmap '" + mHeightmapPath + "': " + Error + ". Using the test heightmap.", Core::ErrorHandler::EErrorLevel::Warning);
            }
        }

        mHeightmap = std::move(Data);
        mResolvedWithAssets = Assets != nullptr;

        for (const auto& Component : GetComponents()) {
            if (auto* Landscape{CoreUObject::Cast<Engine::ULandscapeComponent>(Component.get())}; Landscape != nullptr) {
                Landscape->UpdateFromHeightmap(*mHeightmap);
            } else if (auto* Collision{CoreUObject::Cast<Engine::ULandscapeHeightfieldCollisionComponent>(Component.get())}; Collision != nullptr && Collision->IsPhysicsStateCreated()) {
                // 높이가 바뀌었으므로 하이트필드를 새로 만듭니다(65 × 65라 부담이 작습니다).
                Collision->RecreatePhysicsState();
            }
        }
    }

    void Engine::ALandscape::EnsureHeightmapResolved() {
        if (mResolvedWithAssets || GetWorld() == nullptr || GetWorld()->GetAssets() == nullptr) {
            return;
        }

        ResolveHeightmap();

        Int32 Count{};

        for (const auto& Component : GetComponents()) {
            Count += Component->IsA(Engine::ULandscapeComponent::StaticClass()) ? 1 : 0;
        }

        if (Count != GetExpectedComponentCount()) {
            Core::ErrorHandler::Report("Landscape", std::format("Heightmap '{}' needs {} components but the scene has {}. Clear the heightmap path and set it again to rebuild them.", mHeightmapPath, GetExpectedComponentCount(), Count), Core::ErrorHandler::EErrorLevel::Warning);
        }
    }

    bool Engine::ALandscape::IsHeightmapFinal() const {
        return mHeightmapPath.empty() || mResolvedWithAssets;
    }

    Int32 Engine::ALandscape::GetExpectedComponentCount() const {
        const Int32 Quads{Engine::ULandscapeComponent::ComponentSizeQuads};

        return ((mHeightmap->mWidth - 1) / Quads) * ((mHeightmap->mHeight - 1) / Quads);
    }

    /**
     * @brief 예: 129×129, 액터 위치 (100, 0, 0), 스케일 1 → 시작 칸 (0,0) (64,0) (0,64) (64,64), 컴포넌트 위치 (100,0) (164,0) (100,64) (164,64).
     */
    void Engine::ALandscape::RebuildComponents() {
        Engine::USceneComponent* Root{GetRootComponent()};

        if (Root == nullptr || !IsHeightmapFinal()) {
            return;
        }

        Core::TArray<Engine::UActorComponent*> Old{};

        for (const auto& Component : GetComponents()) {
            if (Component->IsA(Engine::ULandscapeComponent::StaticClass()) || Component->IsA(Engine::ULandscapeHeightfieldCollisionComponent::StaticClass())) {
                Old.push_back(Component.get());
            }
        }

        for (Engine::UActorComponent* Component : Old) {
            RemoveComponent(Component);
        }

        const Int32 Quads{Engine::ULandscapeComponent::ComponentSizeQuads};
        const FTransform RootTransform{Root->GetTransform()};

        for (Int32 BaseY{}; BaseY + Quads < mHeightmap->mHeight; BaseY += Quads) {
            for (Int32 BaseX{}; BaseX + Quads < mHeightmap->mWidth; BaseX += Quads) {
                auto Component{CoreUObject::NewObject<Engine::ULandscapeComponent>()};
                Component->SetName(std::format("LandscapeComponent_{}_{}", BaseX / Quads, BaseY / Quads));
                Component->SetSectionBase(BaseX, BaseY);
                Component->UpdateFromHeightmap(*mHeightmap);

                // 시작 칸만큼 로컬에서 이동한 뒤 루트 변환을 적용합니다. 스케일 2면 64칸 = 128m 떨어집니다.
                const FTransform Offset{FVector{static_cast<float>(BaseX), static_cast<float>(BaseY), 0.0f}, FQuat{}, FVector{1.0f, 1.0f, 1.0f}};
                Component->SetTransform(Offset * RootTransform);

                AddComponent(std::move(Component));

                // 언리얼처럼 렌더 컴포넌트 하나에 충돌 컴포넌트 하나를 같은 시작 칸·같은 위치로 짝지웁니다.
                auto Collision{CoreUObject::NewObject<Engine::ULandscapeHeightfieldCollisionComponent>()};
                Collision->SetName(std::format("LandscapeCollision_{}_{}", BaseX / Quads, BaseY / Quads));
                Collision->SetSectionBase(BaseX, BaseY);
                Collision->SetTransform(Offset * RootTransform);

                AddComponent(std::move(Collision));
            }
        }
    }

    const std::shared_ptr<Engine::FHeightmapData>& Engine::ALandscape::GetHeightmap() const {
        return mHeightmap;
    }

    /**
     * @brief 월드 → 로컬 → 칸의 높이 → 다시 월드.
     * @details 예: 액터 위치 (100, 0, 0), 스케일 (2, 2, 1). 월드 (102, 0)은 로컬 (1, 0)이고, 그 칸의 로컬 높이가 0.39면 월드 Z도 0.39m입니다.
     */
    std::optional<float> Engine::ALandscape::GetHeightAtLocation(const FVector& WorldLocation) const {
        const FTransform ActorToWorld{GetActorTransform()};
        const FVector Local{ActorToWorld.InverseTransformPosition(WorldLocation)};
        const std::optional<float> LocalHeight{mHeightmap->GetHeightAtLocation(FVector2{Local.x, Local.y})};

        if (!LocalHeight) {
            return std::nullopt;
        }

        return ActorToWorld.TransformPosition(FVector{Local.x, Local.y, *LocalHeight}).z;
    }

    /**
     * @brief 노멀은 스케일로 나눈 뒤 회전만 적용합니다.
     * @details 예: X 스케일 2(지형을 X로 두 배 늘림)면 경사가 절반으로 완만해집니다. 로컬 노멀 (−0.6, 0, 0.8)의 X를 2로 나누면 (−0.3, 0, 0.8) → 정규화해 덜 기운 노멀이 됩니다.
     *          스케일을 곱하면 반대로 더 기울어서 틀립니다.
     */
    std::optional<FVector> Engine::ALandscape::GetNormalAtLocation(const FVector& WorldLocation) const {
        const FTransform ActorToWorld{GetActorTransform()};
        const FVector& Scale{ActorToWorld.mScale};

        if (Scale.x == 0.0f || Scale.y == 0.0f || Scale.z == 0.0f) {
            return std::nullopt;
        }

        const FVector Local{ActorToWorld.InverseTransformPosition(WorldLocation)};
        const std::optional<FVector> LocalNormal{mHeightmap->GetNormalAtLocation(FVector2{Local.x, Local.y})};

        if (!LocalNormal) {
            return std::nullopt;
        }

        const FVector Unscaled{LocalNormal->x / Scale.x, LocalNormal->y / Scale.y, LocalNormal->z / Scale.z};

        return ActorToWorld.TransformVectorNoScale(Unscaled).Normalized();
    }

}
