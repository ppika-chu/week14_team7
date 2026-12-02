/**
 * @file FGameViewportClient.cpp
 * @brief 실행 월드의 활성 카메라 선택과 입력·뷰포트 갱신에 대한 구현입니다.
 * @ingroup Engine
 */

#include "Engine/FGameViewportClient.h"
#include "Engine/Engine.h"
#include "Engine/UWorld.h"
#include "Engine/AI/Navigation/UNavigationSystemBase.h"
#include "Engine/Component/UCameraComponent.h"
#include "Engine/Component/UCapsuleComponent.h"
#include "Engine/Component/UPathFollowingComponent.h"
#include "Engine/AActor.h"
#include "CoreUObject/Reflection/Cast.h"
#include "Engine/APlayerCameraManager.h"
#include "Engine/FSceneViewport.h"
#include "Core/Input.h"
#include "Core/Log/Log.h"
#include "Core/Math/FRay.h"
#include "Engine/FSceneViewFamily.h"
#include "Engine/FPrimitiveDrawInterface.h"
#include "Core/Literals.h"
#include "Engine/PhysicsBodyDrawing.h"
#include "Engine/AI/Navigation/UNavigationSystemBase.h"
#include "RenderCore/IRendererModule.h"

#include <algorithm>
#include <cmath>

namespace Engine {

    namespace {

        DEFINE_LOG_CATEGORY_STATIC(LogGameViewport, Log, All);

        /** @brief 커서 피킹 레이의 최대 거리(m)입니다. 화면에 보이는 먼 지형까지 닿도록 넉넉히 잡습니다. */
        constexpr float CursorTraceDistance{10000.0f};

        /** @brief 로그에 쓸 길 찾기 결과 이름입니다. */
        const char* ToString(Engine::ENavigationQueryResult Result) {
            switch (Result) {
                case Engine::ENavigationQueryResult::Success: return "Success";
                case Engine::ENavigationQueryResult::Fail: return "Fail";
                case Engine::ENavigationQueryResult::Error: return "Error";
                default: return "Invalid";
            }
        }

        /** @brief 액터가 가진 첫 번째 T 컴포넌트를 찾습니다(언리얼 FindComponentByClass). 없으면 nullptr입니다. */
        template <typename T>
        T* FindComponent(const Engine::AActor& Actor) {
            for (const auto& Component : Actor.GetComponents()) {
                T* Found{CoreUObject::Cast<T>(Component.get())};

                if (Found != nullptr) {
                    return Found;
                }
            }

            return nullptr;
        }

        /**
         * @brief 플레이어 캡슐 크기로 길 찾기 에이전트를 만듭니다(언리얼 GetNavAgentPropertiesRef가 캡슐에서 복사하는 값).
         * @details 캡슐이 없으면 기본값(반경 0.4m, 키 1.8m)을 씁니다. 예: 반경 0.5m·반높이 1m 캡슐이면 반경 0.5m, 키 2m입니다.
         */
        Engine::FNavAgentProperties MakeAgentProperties(const Engine::AActor& Player) {
            Engine::FNavAgentProperties Agent{};
            const Engine::UCapsuleComponent* Capsule{FindComponent<Engine::UCapsuleComponent>(Player)};

            if (Capsule != nullptr) {
                Agent.mAgentRadius = Capsule->GetScaledCapsuleRadius().GetBase();
                Agent.mAgentHeight = Capsule->GetScaledCapsuleHalfHeight().GetBase() * 2.0f;
            }

            return Agent;
        }

        /**
         * @brief 클릭한 목적지에 갈 수 있는지를 나눕니다. 표시 색과 모양을 정할 때 씁니다.
         */
        enum class ECursorGoal {
            Unknown,     ///< 길 찾기를 하지 않았습니다(내비 시스템이나 플레이어가 없음).
            Reachable,   ///< 경로 끝이 목적지입니다.
            Partial,     ///< 경로는 있지만 끝이 목적지에서 에이전트 반경보다 멉니다(가장 가까운 곳까지만 감).
            Unreachable  ///< 길을 찾지 못했습니다.
        };

        /**
         * @brief 길 찾기 결과로 목적지에 갈 수 있는지 판단합니다.
         * @details Detour는 목적지에 못 가도 가장 가까운 곳까지의 경로를 Success로 돌려줍니다. 그래서 경로 끝과 목적지의 수평 거리로 부분 경로를 가려냅니다.
         *          예: 반경 0.4m, 경로 끝이 목적지에서 3m 떨어져 있으면 Partial입니다.
         * @param[in] Path 마지막 클릭의 길 찾기 결과입니다.
         * @param[in] Goal 클릭한 지형 지점입니다.
         * @param[in] AgentRadius 이보다 가까우면 도착으로 봅니다.
         */
        ECursorGoal ClassifyCursorGoal(const std::optional<Engine::FPathFindingResult>& Path, const FVector& Goal, float AgentRadius) {
            if (!Path) {
                return ECursorGoal::Unknown;
            }

            if (Path->mResult != Engine::ENavigationQueryResult::Success || Path->mPath == nullptr || Path->mPath->mPathPoints.empty()) {
                return ECursorGoal::Unreachable;
            }

            const FVector End{Path->mPath->mPathPoints.back()};
            const FVector Gap{End.x - Goal.x, End.y - Goal.y, 0.0f};

            return Gap.Length() > AgentRadius ? ECursorGoal::Partial : ECursorGoal::Reachable;
        }

        /**
         * @brief 클릭한 지형 지점에 면을 따라 눕힌 표시를 그립니다(언리얼 Top Down 템플릿의 클릭 커서 표시).
         * @details 크기를 카메라 거리에 비례시켜 멀리 찍어도 화면에서 비슷한 크기로 보입니다.
         *          예: 카메라에서 50m 떨어진 지점이면 반지름 1m입니다.
         *          갈 수 있으면 초록 고리, 근처까지만 가면 노란 고리, 못 가면 빨간 X, 길 찾기를 안 했으면 흰 고리입니다.
         * @param[in,out] Draw 이번 프레임 도형을 쌓을 그리기 목록입니다.
         * @param[in] Hit 클릭한 지형 지점입니다.
         * @param[in] CameraLocation 크기를 정할 카메라 위치입니다.
         * @param[in] Goal 목적지에 갈 수 있는지입니다.
         */
        void DrawCursorHit(Engine::FPrimitiveDrawInterface& Draw, const Engine::FHitResult& Hit, const FVector& CameraLocation, ECursorGoal Goal) {
            using namespace Core::Literals;

            const FVector Color{Goal == ECursorGoal::Reachable     ? FVector{0.2f, 0.9f, 0.3f}
                                : Goal == ECursorGoal::Partial     ? FVector{1.0f, 0.85f, 0.1f}
                                : Goal == ECursorGoal::Unreachable ? FVector{1.0f, 0.2f, 0.2f}
                                                                   : FVector{1.0f, 1.0f, 1.0f}};
            const float Size{std::max(Hit.mLocation.Distance(CameraLocation) * 0.02f, 0.1f)};
            const FVector& Normal{Hit.mNormal};

            // 노멀에 수직인 두 축. 노멀이 거의 위쪽(Z)이면 X축을 기준으로 잡아 외적이 0이 되지 않게 합니다.
            const FVector Reference{std::abs(Normal.z) < 0.99f ? FVector{0.0f, 0.0f, 1.0f} : FVector{1.0f, 0.0f, 0.0f}};
            const FVector AxisU{Normal.Cross(Reference).Normalized()};
            const FVector AxisV{Normal.Cross(AxisU)};

            // 못 가는 곳은 면 위에 X를 그립니다. 두 대각선의 길이는 고리 지름과 같습니다.
            if (Goal == ECursorGoal::Unreachable) {
                const FVector Diagonal1{(AxisU + AxisV).Normalized() * Size};
                const FVector Diagonal2{(AxisU - AxisV).Normalized() * Size};
                Draw.DrawLine(Hit.mLocation - Diagonal1, Hit.mLocation + Diagonal1, Color, false, 3.0f);
                Draw.DrawLine(Hit.mLocation - Diagonal2, Hit.mLocation + Diagonal2, Color, false, 3.0f);

                return;
            }

            // 경사면이어도 면을 따라 눕습니다. 지면에 묻히지 않게 깊이 검사를 끕니다.
            Draw.DrawArc(Hit.mLocation, AxisU, AxisV, Core::FLength::FromBase(Size), 0_rad, 1_turn, Color, false, 2.0f);
        }

        /**
         * @brief 플레이어가 아직 걸어야 할 경로를 주황 선으로 그립니다(언리얼 탑다운 템플릿의 경로 표시).
         * @details 플레이어 발밑 → 지금 향하는 코너 → … → 끝 점 순서입니다. 지나온 구간은 그리지 않아 걸을수록 선이 줄어듭니다.
         *          예: 코너 0,1,2,3 중 2번을 향하는 중이면 (플레이어) → 2 → 3만 그립니다.
         * @param[in] Draw 선을 쌓을 월드 디버그 목록입니다.
         * @param[in] PathFollowing 플레이어의 경로 따라가기입니다. 이동 중이 아니면 아무것도 그리지 않습니다.
         * @param[in] PlayerLocation 플레이어 액터 위치(캡슐 중심)입니다.
         */
        void DrawRemainingPath(Engine::FPrimitiveDrawInterface& Draw, const Engine::UPathFollowingComponent& PathFollowing, const FVector& PlayerLocation) {
            const Engine::FNavPathSharedPtr& Path{PathFollowing.GetPath()};
            const Index_t Next{PathFollowing.GetNextPathIndex()};

            if (PathFollowing.GetStatus() != Engine::EPathFollowingStatus::Moving || Path == nullptr || Next == 0 || Next >= Path->mPathPoints.size()) {
                return;
            }

            const FVector Color{1.0f, 0.5f, 0.1f};
            // 선이 지면에 묻혀 깜빡이지 않게 살짝 띄웁니다.
            const FVector Lift{0.0f, 0.0f, 0.05f};
            const Core::TArray<FVector>& Points{Path->mPathPoints};

            // 출발은 플레이어 발밑입니다. 캡슐 중심 대신 직전 코너 높이를 써서 선이 지면을 따라가게 합니다.
            FVector Previous{PlayerLocation.x, PlayerLocation.y, Points[Next - 1].z};

            for (Index_t Index{Next}; Index < Points.size(); ++Index) {
                Draw.DrawLine(Previous + Lift, Points[Index] + Lift, Color, false, 3.0f);
                Previous = Points[Index];
            }
        }

    }

    /**
     * @brief 전달받은 설정과 의존성으로 FGameViewportClient의 초기 상태를 구성합니다.
     */
    Engine::FGameViewportClient::FGameViewportClient(Engine::UEngine* Engine)
		: mEngine{Engine} {
    }

    /**
     * @brief 엔진에서 월드 핸들을 검증하고 실행 뷰포트의 대상을 교체합니다.
     */
    bool Engine::FGameViewportClient::SetWorld(Engine::FWorldHandle World) {
        const Engine::UWorld* Target{mEngine != nullptr ? mEngine->GetWorld(World) : nullptr};

        if (World.IsValid() && (Target == nullptr || (Target->GetWorldType() != Engine::EWorldType::Game && Target->GetWorldType() != Engine::EWorldType::PIE))) {
            return false;
        }

        mWorld = World;
        // 이전 월드의 클릭 지점과 길이 새 월드에 남지 않게 비웁니다.
        mCursorHit.reset();
        mCursorPath.reset();

        return true;
    }

    /**
     * @brief 이 클라이언트가 그리는 월드의 핸들을 반환합니다.
     */
    Engine::FWorldHandle Engine::FGameViewportClient::GetWorldHandle() const {
        return mWorld;
    }

    /**
     * @brief 실행 월드의 활성 카메라로 뷰포트 크기에 맞는 장면 뷰를 계산합니다.
     */
    bool Engine::FGameViewportClient::CalcSceneView(const FVector2& Size, Engine::FSceneView& View) const {
        const Engine::UWorld* World{mEngine != nullptr ? mEngine->GetWorld(mWorld) : nullptr};
        const Engine::APlayerCameraManager* CameraManager{World != nullptr ? World->GetPlayerCameraManager() : nullptr};

        if (CameraManager != nullptr && CameraManager->HasCameraCache()) {
            return CameraManager->GetCameraCacheView().CalcSceneView(Size, View);
        }

        const Engine::UCameraComponent* Camera{World != nullptr ? World->GetActiveCamera() : nullptr};

        return Camera != nullptr && Camera->GetCameraView(Size, View);
    }

    void Engine::FGameViewportClient::SetDepthOfFieldShowFlag(bool Enabled) {
        mShowDepthOfField = Enabled;
    }

    void Engine::FGameViewportClient::SetPhysicsBodiesView(bool Enabled, float LineThickness) {
        mPhysicsBodyLineThickness = Enabled ? LineThickness : 0.0f;
    }

    void Engine::FGameViewportClient::SetNavigationView(bool Enabled) {
        mNavigationView = Enabled;
    }

    /**
     * @brief 게임 뷰포트가 연결된 월드에 프레임 입력을 전달합니다.
     */
    void Engine::FGameViewportClient::ProcessInput(const Core::FInput& Input, float DeltaTime, const std::optional<Engine::FGameViewportCursor>& Cursor) {
        Engine::UWorld* World{mEngine != nullptr ? mEngine->GetWorld(mWorld) : nullptr};

        if (World == nullptr) {
            return;
        }

        // 커서 아래 광선을 매 프레임 월드에 넘깁니다. 스크립트가 World.GetHitResultUnderCursor로 읽습니다.
        // 캡처 중(커서 없음)이거나 역투영에 실패하면 비웁니다.
        FRay Ray{};
        const bool HasRay{Cursor && DeprojectCursor(*Cursor, Ray)};
        World->SetCursorRay(HasRay ? std::optional<FRay>{Ray} : std::nullopt);

        World->Input(Input, DeltaTime);

        // 커서가 보이는 상태의 왼쪽 클릭만 월드 레이로 바꿉니다. 캡처 중에는 Cursor가 없습니다.
        if (!Cursor || !Input.WasPressed(Core::EKey::MouseLeft, Core::EInputRoute::Game)) {
            return;
        }

        // 클릭 한 번에 한 번만 검사합니다. 빗나가면 이전 지점과 길을 지웁니다.
        Engine::FHitResult Hit{};
        mCursorPath.reset();

        if (!HasRay || !World->RaycastLandscape(Ray, CursorTraceDistance, Hit)) {
            mCursorHit.reset();
            MACAW_LOG(LogGameViewport, Log, "Cursor ({:.0f}, {:.0f}) hit no landscape", Cursor->mPosition.x, Cursor->mPosition.y);

            return;
        }

        mCursorHit = Hit;
        MACAW_LOG(LogGameViewport, Log, "Cursor ({:.0f}, {:.0f}) -> landscape ({:.2f}, {:.2f}, {:.2f}) normal ({:.3f}, {:.3f}, {:.3f})",
                  Cursor->mPosition.x, Cursor->mPosition.y,
                  Hit.mLocation.x, Hit.mLocation.y, Hit.mLocation.z, Hit.mNormal.x, Hit.mNormal.y, Hit.mNormal.z);

        // 플레이어에서 클릭 지점까지 길을 찾습니다(언리얼 SimpleMoveToLocation → FindPathSync).
        Engine::UNavigationSystemBase* Navigation{World->GetNavigationSystem()};
        Engine::AActor* Player{GetPlayerActor()};

        if (Navigation == nullptr || Player == nullptr) {
            MACAW_LOG(LogGameViewport, Warning, "Cannot find a path: {}", Navigation == nullptr ? "no navigation system" : "no player");

            return;
        }

        const FVector Start{Player->GetActorLocation()};
        const Engine::FNavAgentProperties Agent{MakeAgentProperties(*Player)};
        mCursorPath = Navigation->FindPathSync(Agent, Engine::FPathFindingQuery{Start, Hit.mLocation});

        const Index_t PointCount{mCursorPath->mPath != nullptr ? mCursorPath->mPath->mPathPoints.size() : 0};
        MACAW_LOG(LogGameViewport, Log, "Path ({:.2f}, {:.2f}, {:.2f}) -> ({:.2f}, {:.2f}, {:.2f}): {}, {} points",
                  Start.x, Start.y, Start.z, Hit.mLocation.x, Hit.mLocation.y, Hit.mLocation.z, ToString(mCursorPath->mResult), PointCount);

        // 찾은 길을 플레이어의 경로 따라가기에 넘깁니다. 진행 중이던 이동은 RequestMove가 Aborted로 끝냅니다.
        Engine::UPathFollowingComponent* PathFollowing{FindComponent<Engine::UPathFollowingComponent>(*Player)};

        if (PathFollowing == nullptr) {
            MACAW_LOG(LogGameViewport, Warning, "Cannot follow the path: player has no UPathFollowingComponent");

            return;
        }

        // 길을 못 찾았으면 이전 목적지로 계속 가지 않도록 멈춥니다(새 클릭이 이전 이동을 취소).
        if (mCursorPath->mResult != Engine::ENavigationQueryResult::Success || !PathFollowing->RequestMove(mCursorPath->mPath, Agent)) {
            PathFollowing->AbortMove();
        }
    }

    const std::optional<Engine::FHitResult>& Engine::FGameViewportClient::GetCursorHit() const {
        return mCursorHit;
    }

    const std::optional<Engine::FPathFindingResult>& Engine::FGameViewportClient::GetCursorPath() const {
        return mCursorPath;
    }

    std::optional<FVector> Engine::FGameViewportClient::GetPlayerLocation() const {
        const Engine::AActor* Player{GetPlayerActor()};

        if (Player == nullptr) {
            return std::nullopt;
        }

        return Player->GetActorLocation();
    }

    Engine::AActor* Engine::FGameViewportClient::GetPlayerActor() const {
        const Engine::UWorld* World{mEngine != nullptr ? mEngine->GetWorld(mWorld) : nullptr};

        if (World == nullptr) {
            return nullptr;
        }

        // 1) 입력 대상 액터(언리얼 PlayerController가 조종하는 Pawn). 3인칭 맵은 카메라가 별도 액터(Follow Camera)라
        //    카메라 쪽을 먼저 보면 캐릭터 대신 카메라 액터를 잡습니다.
        Engine::AActor* Player{World->GetInputTarget()};

        // 2) 없으면 카메라 매니저가 따라가는 액터(CalcSceneView가 먼저 쓰는 시점과 같은 대상)
        if (Player == nullptr) {
            const Engine::APlayerCameraManager* CameraManager{World->GetPlayerCameraManager()};
            Player = CameraManager != nullptr ? CameraManager->GetViewTarget() : nullptr;
        }

        // 3) 없으면 활성 카메라를 가진 액터
        if (Player == nullptr) {
            const Engine::UCameraComponent* Camera{World->GetActiveCamera()};
            Player = Camera != nullptr ? Camera->GetOwner() : nullptr;
        }

        return Player;
    }

    bool Engine::FGameViewportClient::ShouldShowMouseCursor() const {
        const Engine::UWorld* World{mEngine != nullptr ? mEngine->GetWorld(mWorld) : nullptr};

        return World != nullptr && World->ShouldShowMouseCursor();
    }

    /**
     * @details 예: 이미지가 화면 (100, 50)에서 640×360으로 표시되고 렌더 타깃이 1280×720이면, 마우스 (420, 230)은 (640, 360)입니다.
     */
    std::optional<Engine::FGameViewportCursor> Engine::FGameViewportClient::MakeCursor(const FVector2& Mouse, const FVector2& Origin, const FVector2& DisplaySize, const FVector2& TargetSize) {
        if (DisplaySize.x <= 0.0f || DisplaySize.y <= 0.0f || TargetSize.x <= 0.0f || TargetSize.y <= 0.0f || !Mouse.IsFinite()) {
            return std::nullopt;
        }

        const FVector2 Local{Mouse.x - Origin.x, Mouse.y - Origin.y};

        if (Local.x < 0.0f || Local.y < 0.0f || Local.x >= DisplaySize.x || Local.y >= DisplaySize.y) {
            return std::nullopt;
        }

        return Engine::FGameViewportCursor{{Local.x * TargetSize.x / DisplaySize.x, Local.y * TargetSize.y / DisplaySize.y}, TargetSize};
    }

    bool Engine::FGameViewportClient::DeprojectCursor(const Engine::FGameViewportCursor& Cursor, FRay& Ray) const {
        Engine::FSceneView View{};

        return CalcSceneView(Cursor.mViewportSize, View) && View.Deproject(Cursor.mPosition, Ray);
    }

    /**
     * @brief 뷰포트 또는 패널의 현재 내용을 그립니다.
     */
    void Engine::FGameViewportClient::Draw(Engine::FSceneViewport* Viewport) {
        Engine::UWorld* World{mEngine != nullptr ? mEngine->GetWorld(mWorld) : nullptr};
        RenderCore::IRendererModule* Renderer{mEngine != nullptr ? mEngine->GetRenderer() : nullptr};
        Engine::FSceneView View{};

        if (Viewport == nullptr || World == nullptr || World->GetScene() == nullptr || Renderer == nullptr || !CalcSceneView(Viewport->GetSize(), View)) {
            return;
        }

        Engine::FSceneViewFamily Family{World->GetScene(), Viewport->GetRenderTarget(), View, nullptr};
        Family.mShowFlags.mDepthOfField = mShowDepthOfField;

        if (World->GetNavigationSystem() != nullptr) {
            World->GetNavigationSystem()->UpdateNavigationGuidance(*World);
        }

        if (mNavigationView && World->GetNavigationSystem() != nullptr) {
            World->GetNavigationSystem()->DrawDebugNavigation(*World);
        }

        const Engine::AActor* Player{GetPlayerActor()};

        // 저장한 클릭 지점을 매 프레임 그립니다. 월드 디버그 목록은 프레임 끝에 비워지므로 여기서 다시 쌓습니다.
        // 도착 판정 반경은 길 찾기에 쓴 플레이어 캡슐 반경과 같습니다.
        if (mCursorHit) {
            const float AgentRadius{Player != nullptr ? MakeAgentProperties(*Player).mAgentRadius : Engine::FNavAgentProperties{}.mAgentRadius};
            DrawCursorHit(World->GetDebugDraw(), *mCursorHit, View.mLocation, ClassifyCursorGoal(mCursorPath, mCursorHit->mLocation, AgentRadius));
        }

        // 클릭 이동 중이면 남은 경로를 그립니다. 경로 따라가기가 매 Tick 코너를 넘기므로 걸을수록 짧아집니다.
        if (Player != nullptr) {
            if (const auto* PathFollowing{FindComponent<Engine::UPathFollowingComponent>(*Player)}) {
                DrawRemainingPath(World->GetDebugDraw(), *PathFollowing, Player->GetActorLocation());
            }
        }

        const Engine::FPrimitiveDrawInterface& DebugDraw{World->GetDebugDraw()};
        Engine::FPrimitiveDrawInterface PhysicsOverlay{};

        if (mPhysicsBodyLineThickness > 0.0f) {
            PhysicsOverlay = DebugDraw;
            Engine::PhysicsBodyDrawing::DrawWorldBodies(PhysicsOverlay, *World, mPhysicsBodyLineThickness);
            Family.mEditorElements = &PhysicsOverlay;
            Family.mViewMode = Engine::EViewMode::PhysicsBodies;
        } else if (!DebugDraw.GetLines().empty() || !DebugDraw.GetDebugMeshes().empty()) {
            Family.mEditorElements = &DebugDraw;
        }

        Renderer->BeginRenderingViewFamily(Family);
    }

}
