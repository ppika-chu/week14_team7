/**
 * @file ALandscape.cpp
 * @brief 하이트맵 하나로 지형 전체를 나타내는 액터입니다.
 * @ingroup Engine
 */

#include "Engine/Landscape/ALandscape.h"
#include "Engine/Landscape/FHeightmapData.h"
#include "Engine/Landscape/FLandscapeRenderData.h"
#include "Core/FilePath.h"
#include "Core/Base/ErrorHandler.h"
#include "Core/Math/FTransform.h"
#include "Core/Math/FBox.h"
#include "Core/Math/FRay.h"
#include "Engine/Collision/FHitResult.h"
#include "Asset/FAssetManager.h"
#include "Asset/UTexture2D.h"
#include "Engine/UWorld.h"
#include "Engine/Component/USceneComponent.h"
#include "CoreUObject/Reflection/NewObject.h"
#include "CoreUObject/Reflection/Cast.h"
#include "Engine/Landscape/ULandscapeComponent.h"
#include "Engine/Landscape/ULandscapeHeightfieldCollisionComponent.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <map>
#include <utility>

namespace Engine {

    namespace {
        auto LayerPaths(const FLandscapeTexturePaths& Paths) {
            return Core::TStaticArray<const Core::FString*, FLandscapeLayerTextures::SlotCount>{
                &Paths.mSplatMap, &Paths.mR, &Paths.mG, &Paths.mB, &Paths.mA,
                &Paths.mNormalR, &Paths.mNormalG, &Paths.mNormalB, &Paths.mNormalA};
        }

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

    const FLandscapeTileSizes& ALandscape::GetTileSizes() const {
        return mTileSizes;
    }

    bool ALandscape::SetTileSizes(const FLandscapeTileSizes& Sizes) {
        for (const float Size : {Sizes.mR, Sizes.mG, Sizes.mB, Sizes.mA}) {
            if (!std::isfinite(Size) || Size <= 0.0f) {
                return false;
            }
        }

        if (mTileSizes != Sizes) {
            mTileSizes = Sizes;
            MarkLandscapeMaterialDirty();
        }
        return true;
    }

    const FLandscapeTexturePaths& ALandscape::GetLayerTextures() const {
        return mLayerTextures;
    }

    bool ALandscape::SetLayerTextures(const FLandscapeTexturePaths& Paths) {
        for (const auto* Path : LayerPaths(Paths)) {
            if (Path->find('\0') != Core::FString::npos || (!Path->empty() && Core::FilePath::GetContentMount(Core::FilePath::FromUtf8(*Path)) == Core::FilePath::EContentMount::Invalid)) {
                return false;
            }
        }
        mLayerTextures = Paths;
        ResolveLayerTextures();
        MarkLandscapeMaterialDirty();
        return true;
    }

    const std::shared_ptr<const FLandscapeLayerTextures>& ALandscape::GetResolvedLayerTextures() const {
        return mResolvedLayerTextures;
    }

    void ALandscape::ResolveLayerTextures() {
        auto* Assets{GetWorld() != nullptr ? GetWorld()->GetAssets() : nullptr};
        if (Assets == nullptr) {
            mResolvedLayerTextures.reset();
            return;
        }

        const auto Paths{LayerPaths(mLayerTextures)};
        auto Textures{std::make_shared<FLandscapeLayerTextures>()};
        for (size_t Index{}; Index < Textures->mSlots.size(); ++Index) {
            if (Paths[Index]->empty()) {
                continue;
            }
            const auto Path{Core::FilePath::FromUtf8(*Paths[Index])};
            Core::FString Error{};
            const bool Linear{Index == 0 || Index >= FLandscapeLayerTextures::FirstNormal};
            auto* Texture{Linear ? Assets->LoadLinearTexture(Path, Error) : Assets->LoadTexture(Path, Error)};
            if (Texture == nullptr) {
                Core::ErrorHandler::Report("Landscape", "Cannot load '" + *Paths[Index] + "': " + Error, Core::ErrorHandler::EErrorLevel::Warning);
            }
            Textures->mSlots[Index] = Texture;
        }
        mResolvedLayerTextures = std::move(Textures);
    }

    void ALandscape::MarkLandscapeMaterialDirty() {
        for (const auto& Component : GetComponents()) {
            if (auto* Chunk{CoreUObject::Cast<ULandscapeComponent>(Component.get())}) {
                Chunk->MarkRenderStateDirty();
            }
        }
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
        ResolveLayerTextures();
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

        const Int32 Quads{Engine::ULandscapeComponent::ComponentSizeQuads};
        const FTransform RootTransform{Root->GetTransform()};

        // 새 하이트맵에 필요한 시작 칸인지 검사합니다. 예: 129×129면 (0,0) (64,0) (0,64) (64,64)만 필요합니다.
        const auto IsNeeded{[this, Quads](Int32 BaseX, Int32 BaseY) {
            return BaseX >= 0 && BaseY >= 0 && BaseX % Quads == 0 && BaseY % Quads == 0 && BaseX + Quads < mHeightmap->mWidth && BaseY + Quads < mHeightmap->mHeight;
        }};

        // 기존 컴포넌트를 지우고 새로 만들지 않고, 시작 칸이 같은 것을 다시 씁니다.
        // 에디터 Details 편집 중에는 월드가 dispatch 중이라 RemoveComponent가 거부되고 AddComponent만 성공하므로,
        // 지우고 만드는 방식이면 다시 만들 때마다 컴포넌트가 쌓입니다(같은 칸에 렌더·충돌이 여러 겹).
        std::map<std::pair<Int32, Int32>, Engine::ULandscapeComponent*> Renders{};
        std::map<std::pair<Int32, Int32>, Engine::ULandscapeHeightfieldCollisionComponent*> Collisions{};
        Core::TArray<Engine::UActorComponent*> Extras{};

        for (const auto& Component : GetComponents()) {
            if (auto* Render{CoreUObject::Cast<Engine::ULandscapeComponent>(Component.get())}) {
                const std::pair Key{Render->GetSectionBaseX(), Render->GetSectionBaseY()};

                // 필요 없는 칸이거나 같은 칸의 두 번째 이후(예전에 쌓인 중복)는 지울 대상입니다.
                if (!IsNeeded(Key.first, Key.second) || !Renders.emplace(Key, Render).second) {
                    Extras.push_back(Render);
                }
            } else if (auto* Collision{CoreUObject::Cast<Engine::ULandscapeHeightfieldCollisionComponent>(Component.get())}) {
                const std::pair Key{Collision->GetSectionBaseX(), Collision->GetSectionBaseY()};

                if (!IsNeeded(Key.first, Key.second) || !Collisions.emplace(Key, Collision).second) {
                    Extras.push_back(Collision);
                }
            }
        }

        // 남는 컴포넌트는 지워 봅니다. Details 편집 중이면 거부되므로 개수만 알립니다. 하이트맵을 다시 키우면 그 칸에서 다시 쓰입니다.
        Int32 Stale{};

        for (Engine::UActorComponent* Component : Extras) {
            Stale += RemoveComponent(Component) ? 0 : 1;
        }

        if (Stale > 0) {
            Core::ErrorHandler::Report("Landscape", std::format("{} unused landscape components could not be removed while a property edit is in progress. They stay in the scene until the next rebuild outside an edit.", Stale), Core::ErrorHandler::EErrorLevel::Warning);
        }

        for (Int32 BaseY{}; BaseY + Quads < mHeightmap->mHeight; BaseY += Quads) {
            for (Int32 BaseX{}; BaseX + Quads < mHeightmap->mWidth; BaseX += Quads) {
                const std::pair Key{BaseX, BaseY};

                // 시작 칸만큼 로컬에서 이동한 뒤 루트 변환을 적용합니다. 스케일 2면 64칸 = 128m 떨어집니다.
                const FTransform Offset{FVector{static_cast<float>(BaseX), static_cast<float>(BaseY), 0.0f}, FQuat{}, FVector{1.0f, 1.0f, 1.0f}};
                const FTransform Transform{Offset * RootTransform};

                // 렌더 컴포넌트: 같은 칸의 기존 것을 다시 쓰고, 없으면 새로 만듭니다.
                if (const auto Found{Renders.find(Key)}; Found != Renders.end()) {
                    Found->second->UpdateFromHeightmap(*mHeightmap);
                    Found->second->SetTransform(Transform);
                } else {
                    auto Component{CoreUObject::NewObject<Engine::ULandscapeComponent>()};
                    Component->SetName(std::format("LandscapeComponent_{}_{}", BaseX / Quads, BaseY / Quads));
                    Component->SetSectionBase(BaseX, BaseY);
                    Component->UpdateFromHeightmap(*mHeightmap);
                    Component->SetTransform(Transform);

                    AddComponent(std::move(Component));
                }

                // 언리얼처럼 렌더 컴포넌트 하나에 충돌 컴포넌트 하나를 같은 시작 칸·같은 위치로 짝지웁니다.
                if (const auto Found{Collisions.find(Key)}; Found != Collisions.end()) {
                    Found->second->SetTransform(Transform);

                    // 높이나 위치가 바뀌었을 수 있으므로 하이트필드를 새로 만듭니다(65 × 65라 부담이 작습니다).
                    if (Found->second->IsPhysicsStateCreated()) {
                        Found->second->RecreatePhysicsState();
                    }
                } else {
                    auto Collision{CoreUObject::NewObject<Engine::ULandscapeHeightfieldCollisionComponent>()};
                    Collision->SetName(std::format("LandscapeCollision_{}_{}", BaseX / Quads, BaseY / Quads));
                    Collision->SetSectionBase(BaseX, BaseY);
                    Collision->SetTransform(Transform);

                    AddComponent(std::move(Collision));
                }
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

    /**
     * @details 광선의 시작점과 끝점(시작 + 방향 × MaxDistance)을 둘 다 지형 로컬로 옮겨 로컬 광선을 만듭니다.
     *          지형은 XY와 Z 스케일이 달라 방향만 옮기면 길이가 바뀌지만, 두 점을 옮기면 t(0~1)가 월드와 같아 거리 = t × MaxDistance입니다.
     *          예: MaxDistance 100m에서 t 0.25에 닿으면 거리 25m입니다.
     */
    bool Engine::ALandscape::Raycast(const FRay& WorldRay, float MaxDistance, Engine::FHitResult& OutHit) const {
        FVector Direction{WorldRay.mDirection};

        if (mHeightmap == nullptr || !(MaxDistance > 0.0f) || !WorldRay.mOrigin.IsFinite() || !Direction.IsFinite() || !Direction.Normalize()) {
            return false;
        }

        const FTransform ActorToWorld{GetActorTransform()};
        const FVector& Scale{ActorToWorld.mScale};

        if (Scale.x == 0.0f || Scale.y == 0.0f || Scale.z == 0.0f) {
            return false;
        }

        const FVector WorldStart{WorldRay.mOrigin};
        const FVector WorldEnd{WorldStart + Direction * MaxDistance};
        const FVector LocalStart{ActorToWorld.InverseTransformPosition(WorldStart)};
        const FRay LocalRay{LocalStart, ActorToWorld.InverseTransformPosition(WorldEnd) - LocalStart};

        /** @brief 광선이 상자에 걸린 조각과 그 상자 안의 t 구간입니다. */
        struct FCandidate {
            Engine::ULandscapeComponent* mComponent{};
            float mEntry{};
            float mExit{};
        };

        // 경계에 딱 걸친 삼각형이 부동소수 오차로 빠지지 않게 상자를 조금 키웁니다(로컬 단위, 칸 1 = 1).
        constexpr float BoxPadding{0.001f};
        const FVector Padding{BoxPadding, BoxPadding, BoxPadding};
        Core::TArray<FCandidate> Candidates{};

        // 1) 조각 상자로 후보 고르기. 상자는 조각 로컬이라 시작 칸만큼 옮기면 지형 로컬 상자입니다.
        for (const auto& Component : GetComponents()) {
            auto* Chunk{CoreUObject::Cast<Engine::ULandscapeComponent>(Component.get())};

            if (Chunk == nullptr) {
                continue;
            }

            const FVector Base{static_cast<float>(Chunk->GetSectionBaseX()), static_cast<float>(Chunk->GetSectionBaseY()), 0.0f};
            const FBox& ChunkBox{Chunk->GetCachedLocalBox()};
            const FBox LocalBox{ChunkBox.mMinimum + Base - Padding, ChunkBox.mMaximum + Base + Padding};
            float Entry{};
            float Exit{};

            if (LocalBox.Intersects(LocalRay, 1.0f, Entry, Exit)) {
                Candidates.push_back({Chunk, Entry, Exit});
            }
        }

        // 2) 상자에 먼저 들어가는 조각부터 봅니다.
        std::sort(Candidates.begin(), Candidates.end(), [](const FCandidate& A, const FCandidate& B) { return A.mEntry < B.mEntry; });

        // 3) 조각 안의 칸만 검사합니다. 지금까지 찾은 점보다 늦게 들어가는 조각은 더 가까울 수 없어 멈춥니다.
        constexpr Int32 Quads{Engine::ULandscapeComponent::ComponentSizeQuads};
        std::optional<Engine::FHeightmapHit> Best{};
        Engine::ULandscapeComponent* BestComponent{};

        for (const FCandidate& Candidate : Candidates) {
            if (Best && Candidate.mEntry > Best->mTime) {
                break;
            }

            const Int32 BaseX{Candidate.mComponent->GetSectionBaseX()};
            const Int32 BaseY{Candidate.mComponent->GetSectionBaseY()};
            const std::optional<Engine::FHeightmapHit> Hit{mHeightmap->RaycastCells(LocalRay, Candidate.mEntry, Candidate.mExit, BaseX, BaseY, BaseX + Quads, BaseY + Quads)};

            if (Hit && (!Best || Hit->mTime < Best->mTime)) {
                Best = Hit;
                BestComponent = Candidate.mComponent;
            }
        }

        if (!Best) {
            return false;
        }

        // 4) 결과를 월드로 옮깁니다. 노멀은 GetNormalAtLocation처럼 스케일로 나눈 뒤 회전만 적용합니다.
        const FVector& LocalNormal{Best->mNormal};
        const FVector Unscaled{LocalNormal.x / Scale.x, LocalNormal.y / Scale.y, LocalNormal.z / Scale.z};
        const FVector WorldLocation{ActorToWorld.TransformPosition(Best->mLocation)};
        const FVector WorldNormal{ActorToWorld.TransformVectorNoScale(Unscaled).Normalized()};

        OutHit.Init(WorldStart, WorldEnd);
        OutHit.mBlockingHit = true;
        OutHit.mTime = Best->mTime;
        OutHit.mDistance = Core::FLength::FromBase(Best->mTime * MaxDistance);
        OutHit.mLocation = WorldLocation;
        OutHit.mImpactPoint = WorldLocation;
        OutHit.mNormal = WorldNormal;
        OutHit.mImpactNormal = WorldNormal;
        OutHit.SetActor(BestComponent->GetOwner());
        OutHit.SetComponent(BestComponent);

        return true;
    }

}
