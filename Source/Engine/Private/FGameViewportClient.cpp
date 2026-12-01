/**
 * @file FGameViewportClient.cpp
 * @brief 실행 월드의 활성 카메라 선택과 입력·뷰포트 갱신에 대한 구현입니다.
 * @ingroup Engine
 */

#include "Engine/FGameViewportClient.h"
#include "Engine/Engine.h"
#include "Engine/UWorld.h"
#include "Engine/Component/UCameraComponent.h"
#include "Engine/APlayerCameraManager.h"
#include "Engine/FSceneViewport.h"
#include "Core/Input.h"
#include "Core/Log/Log.h"
#include "Core/Math/FRay.h"
#include "Engine/FSceneViewFamily.h"
#include "Engine/FPrimitiveDrawInterface.h"
#include "Engine/PhysicsBodyDrawing.h"
#include "RenderCore/IRendererModule.h"

namespace Engine {

    namespace {

        DEFINE_LOG_CATEGORY_STATIC(LogGameViewport, Log, All);

        /** @brief 커서 피킹 레이의 최대 거리(m)입니다. 화면에 보이는 먼 지형까지 닿도록 넉넉히 잡습니다. */
        constexpr float CursorTraceDistance{10000.0f};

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
        // 이전 월드의 클릭 지점이 새 월드에 남지 않게 비웁니다.
        mCursorHit.reset();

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

    /**
     * @brief 게임 뷰포트가 연결된 월드에 프레임 입력을 전달합니다.
     */
    void Engine::FGameViewportClient::ProcessInput(const Core::FInput& Input, float DeltaTime, const std::optional<Engine::FGameViewportCursor>& Cursor) {
        Engine::UWorld* World{mEngine != nullptr ? mEngine->GetWorld(mWorld) : nullptr};

        if (World == nullptr) {
            return;
        }

        World->Input(Input, DeltaTime);

        // 커서가 보이는 상태의 왼쪽 클릭만 월드 레이로 바꿉니다. 캡처 중에는 Cursor가 없습니다.
        if (!Cursor || !Input.WasPressed(Core::EKey::MouseLeft, Core::EInputRoute::Game)) {
            return;
        }

        // 클릭 한 번에 한 번만 검사합니다. 빗나가면 이전 지점을 지웁니다.
        FRay Ray{};
        Engine::FHitResult Hit{};

        if (!DeprojectCursor(*Cursor, Ray) || !World->RaycastLandscape(Ray, CursorTraceDistance, Hit)) {
            mCursorHit.reset();
            MACAW_LOG(LogGameViewport, Log, "Cursor ({:.0f}, {:.0f}) hit no landscape", Cursor->mPosition.x, Cursor->mPosition.y);

            return;
        }

        mCursorHit = Hit;
        MACAW_LOG(LogGameViewport, Log, "Cursor ({:.0f}, {:.0f}) -> landscape ({:.2f}, {:.2f}, {:.2f}) normal ({:.3f}, {:.3f}, {:.3f})",
                  Cursor->mPosition.x, Cursor->mPosition.y,
                  Hit.mLocation.x, Hit.mLocation.y, Hit.mLocation.z, Hit.mNormal.x, Hit.mNormal.y, Hit.mNormal.z);
    }

    const std::optional<Engine::FHitResult>& Engine::FGameViewportClient::GetCursorHit() const {
        return mCursorHit;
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
