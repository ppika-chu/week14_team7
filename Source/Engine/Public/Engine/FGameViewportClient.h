/**
 * @file FGameViewportClient.h
 * @brief 실행 월드의 활성 카메라 선택과 입력·뷰포트 갱신에 대한 선언입니다.
 * @ingroup Engine
 */

#pragma once

#include "Engine/FViewportClient.h"
#include "Core/Input.h"
#include "Engine/FWorldHandle.h"
#include "Engine/FSceneView.h"
#include "Engine/Collision/FHitResult.h"
#include "Engine/AI/Navigation/NavigationTypes.h"

#include <optional>

struct FRay;

namespace Engine {

    class UEngine;

    /**
     * @brief 게임 뷰포트 안의 커서 위치입니다. 커서가 보이고 뷰포트 안에 있을 때만 만듭니다.
     */
    struct FGameViewportCursor {
        /** @brief 뷰포트 왼쪽 위 기준 렌더 타깃 픽셀 좌표입니다. */
        FVector2 mPosition{};

        /** @brief 렌더 타깃의 가로·세로 픽셀 크기입니다. */
        FVector2 mViewportSize{};
    };

    /**
     * @brief 실행 월드의 활성 카메라 선택과 입력·뷰포트 갱신를 담당합니다.
     */
    class FGameViewportClient final : public Engine::FViewportClient {
    public:
        /**
         * @brief 전달받은 설정과 의존성으로 FGameViewportClient의 초기 상태를 구성합니다.
         * @param[in] Engine 월드 조회와 실행을 제공할 엔진의 비소유 주소입니다.
         */
        explicit FGameViewportClient(Engine::UEngine* Engine);

    public:
        /**
         * @brief 엔진에서 월드 핸들을 검증하고 실행 뷰포트의 대상을 교체합니다.
         * @param[in] World 클라이언트에 연결할 엔진 소유 월드의 세대 핸들입니다.
         * @return 요청한 처리를 완료하면 true, 실패하면 false입니다.
         */
        bool SetWorld(Engine::FWorldHandle World);

        /**
         * @brief 이 클라이언트가 그리는 월드의 핸들을 반환합니다.
         * @return 조회한 대상의 세대 핸들이며, 대상이 없으면 무효 핸들입니다.
         */
        Engine::FWorldHandle GetWorldHandle() const;

        /**
         * @brief 실행 월드의 활성 카메라로 뷰포트 크기에 맞는 장면 뷰를 계산합니다.
         * @param[in] Size 계산할 뷰포트의 가로·세로 픽셀 크기입니다.
         * @param[out] View 계산한 카메라 뷰·투영 상태를 받을 출력입니다.
         * @return 요청한 처리를 완료하면 true, 실패하면 false입니다.
         */
        bool CalcSceneView(const FVector2& Size, Engine::FSceneView& View) const;

        /** @brief 이 게임 뷰포트의 피사계 심도 표시 플래그를 설정합니다. */
        void SetDepthOfFieldShowFlag(bool Enabled);
        void SetPhysicsBodiesView(bool Enabled, float LineThickness);

        /**
         * @brief 이 게임 뷰포트의 내비메시 표시 여부를 설정합니다.
         * @param[in] Enabled 내비메시를 반투명 오버레이로 그릴지 여부입니다.
         * @note 게임 뷰포트에는 에디터의 Show Flag가 전달되지 않아 설정 함수를 따로 둡니다.
         */
        void SetNavigationView(bool Enabled);

        /**
         * @brief 연결된 월드가 커서를 보이길 원하는지 반환합니다. PIE와 독립 실행이 같은 규칙을 씁니다.
         * @details false(기본값)면 게임 입력 포커스가 있는 동안 마우스를 캡처해 시점 조작에 씁니다.
         *          true면 캡처하지 않고 커서를 보여 클릭 위치를 그대로 씁니다(언리얼 bShowMouseCursor).
         * @return 커서를 보여야 하면 true, 월드가 없거나 캡처 모드면 false입니다.
         */
        bool ShouldShowMouseCursor() const;

        /**
         * @brief 화면 마우스 좌표를 게임 뷰포트 안 좌표로 바꿉니다.
         * @param[in] Mouse 입력이 보고한 마우스 좌표입니다.
         * @param[in] Origin 같은 좌표계에서 뷰포트 이미지의 왼쪽 위입니다.
         * @param[in] DisplaySize 화면에 표시된 뷰포트 이미지 크기입니다.
         * @param[in] TargetSize 렌더 타깃 픽셀 크기입니다.
         * @return 마우스가 뷰포트 안에 있으면 렌더 타깃 픽셀 좌표, 밖이면 nullopt입니다.
         */
        static std::optional<Engine::FGameViewportCursor> MakeCursor(const FVector2& Mouse, const FVector2& Origin, const FVector2& DisplaySize, const FVector2& TargetSize);

        /**
         * @brief 뷰포트 안 커서 좌표에서 카메라 시작 월드 레이를 만듭니다(언리얼 DeprojectScreenPositionToWorld).
         * @param[in] Cursor 뷰포트 안 커서 좌표입니다.
         * @param[out] Ray 정규화된 방향의 월드 레이입니다.
         * @return 카메라가 있고 레이를 만들었으면 true입니다.
         */
        bool DeprojectCursor(const Engine::FGameViewportCursor& Cursor, FRay& Ray) const;

        /**
         * @brief 게임 뷰포트가 연결된 월드에 프레임 입력을 전달합니다.
         * @param[in] Input 키·마우스 상태를 조회할 공통 입력입니다.
         * @param[in] DeltaTime 프레임에서 진행할 초 단위 시간입니다.
         * @param[in] Cursor 커서가 보이고 뷰포트 안에 있을 때의 좌표입니다. 캡처 중이거나 밖이면 nullopt입니다.
         */
        void ProcessInput(const Core::FInput& Input, float DeltaTime, const std::optional<Engine::FGameViewportCursor>& Cursor);

        /**
         * @brief 마지막 왼쪽 클릭이 닿은 지형 지점을 반환합니다(언리얼 GetHitResultUnderCursor 결과를 저장해 둔 것).
         * @return 클릭한 곳에 지형이 있었으면 결과, 지형을 빗나갔거나 아직 클릭하지 않았으면 nullopt입니다.
         */
        const std::optional<Engine::FHitResult>& GetCursorHit() const;

        /**
         * @brief 클릭 이동의 출발점인 플레이어 위치를 반환합니다(언리얼 PlayerController::GetPawn()->GetActorLocation()).
         * @details 플레이어 폰 조회가 없어 카메라가 따라가는 액터를 씁니다. 카메라 매니저의 뷰 타깃이 있으면 그 액터,
         *          없으면 활성 카메라 컴포넌트를 가진 액터입니다. 예: 3인칭 캐릭터에 붙은 카메라면 그 캐릭터 위치입니다.
         * @return 플레이어 액터의 월드 위치이며, 월드나 카메라가 없으면 nullopt입니다.
         */
        std::optional<FVector> GetPlayerLocation() const;

        /**
         * @brief 클릭 이동을 맡길 플레이어 액터를 반환합니다(언리얼 PlayerController::GetPawn()).
         * @details GetPlayerLocation과 같은 규칙으로 찾습니다. 카메라 매니저의 뷰 타깃, 없으면 활성 카메라를 가진 액터입니다.
         * @return 플레이어 액터이며, 월드나 카메라가 없으면 nullptr입니다.
         */
        Engine::AActor* GetPlayerActor() const;

        /**
         * @brief 마지막 클릭 지점까지 찾은 길을 반환합니다(언리얼 SimpleMoveToLocation이 FindPathSync로 얻는 결과).
         * @details 따라 걷기(B3 UPathFollowingComponent)가 이 결과를 읽습니다. mResult로 성공·실패·시스템 오류를 구분합니다.
         * @return 클릭이 지형에 닿고 내비 시스템과 플레이어가 있었으면 질의 결과, 아니면 nullopt입니다.
         */
        const std::optional<Engine::FPathFindingResult>& GetCursorPath() const;

        /**
         * @brief 뷰포트 또는 패널의 현재 내용을 그립니다.
         * @param[in] Viewport 출력 타깃과 크기를 제공하는 뷰포트입니다.
         */
        void Draw(Engine::FSceneViewport* Viewport) override;

    private:
        /**
         * @brief 월드 조회와 실행을 제공하는 엔진의 비소유 주소입니다.
         */
        Engine::UEngine* mEngine{};

        /**
         * @brief 클라이언트가 사용하는 실행 월드의 세대 핸들입니다.
         */
        Engine::FWorldHandle mWorld{};

        /**
         * @brief 마지막 왼쪽 클릭이 닿은 지형 지점입니다. 클릭할 때만 바뀌고, 월드가 바뀌면 비웁니다.
         */
        std::optional<Engine::FHitResult> mCursorHit{};

        /**
         * @brief 마지막 클릭 지점까지 찾은 길입니다. mCursorHit와 함께 바뀌고, 월드가 바뀌면 비웁니다.
         */
        std::optional<Engine::FPathFindingResult> mCursorPath{};
        bool mShowDepthOfField{true};
        float mPhysicsBodyLineThickness{};

        /** @brief 이 뷰포트가 내비메시 오버레이를 그릴지 여부입니다. */
        bool mNavigationView{};
    };

}
