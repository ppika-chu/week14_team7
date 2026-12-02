/**
 * @file UPathFollowingComponent.h
 * @brief 내비 경로의 코너를 차례로 따라가며 이번 프레임에 원하는 이동 속도를 계산합니다.
 * @ingroup Engine
 */

#pragma once

#include "Engine/Component/UActorComponent.h"
#include "Engine/AI/Navigation/NavigationTypes.h"
#include "Engine/AI/Navigation/FNavAgentProperties.h"

#include <optional>

#include "UPathFollowingComponent.generated.h"

namespace Engine {

    class UNavMovementComponent;

    /**
     * @brief 경로 따라가기의 현재 상태입니다(언리얼 EPathFollowingStatus).
     */
    enum class EPathFollowingStatus {
        Idle,  ///< 따라갈 경로가 없습니다.
        Moving ///< 경로를 따라 움직이는 중입니다.
    };

    /**
     * @brief 마지막 이동 요청이 끝난 이유입니다(언리얼 EPathFollowingResult).
     */
    enum class EPathFollowingResult {
        None,    ///< 아직 끝난 이동이 없습니다.
        Success, ///< 마지막 코너에 도착했습니다.
        Aborted, ///< 새 요청이나 직접 입력으로 중단했습니다.
        Blocked, ///< 1초 동안 5cm도 못 움직였고, 한 번 다시 찾은 길로도 막혀 멈췄습니다.
        Invalid  ///< 경로가 비었거나 내비메시 재빌드로 무효가 되었습니다.
    };

    /**
     * @brief 내비 경로를 따라가는 속도를 만드는 컴포넌트입니다(언리얼 UPathFollowingComponent).
     * @details 매 Tick 원하는 속도를 계산해 같은 액터의 이동 컴포넌트(UNavMovementComponent, 예: CharacterMovement)에 RequestDirectMove로 넘깁니다.
     *          그래서 스크립트 없이 엔진만으로 걷습니다. 이동 컴포넌트가 없으면 속도만 계산하고 GetMoveVelocity로 읽어 갈 수 있습니다.
     *          매 Tick 다음 코너까지의 수평 방향 × 최대 속도를 구하고, 코너가 도착 반경 안에 들어오면 다음 코너로 넘어갑니다.
     *          예: 코너 (0,0) → (5,0) → (5,5), 반경 0.4m면 (4.7, 0)에서 두 번째 코너를 지나 (5,5) 방향으로 바뀝니다.
     */
    UCLASS()
    class UPathFollowingComponent final : public Engine::UActorComponent {
        GENERATED_BODY()

    public:
        /**
         * @brief 기본 설정으로 UPathFollowingComponent 객체를 초기화합니다.
         */
        UPathFollowingComponent();

        /**
         * @brief 객체 수명을 끝내고 소유한 자원을 정리합니다.
         */
        ~UPathFollowingComponent() override;

    public:
        /**
         * @brief Game·PIE 실행 중 다음 코너를 고르고 원하는 속도를 갱신합니다.
         * @param[in] DeltaTime 이번 갱신의 초 단위 시간입니다.
         */
        void Tick(float DeltaTime) override;

        /**
         * @brief 새 경로를 따라가기 시작합니다. 진행 중이던 이동은 Aborted로 끝냅니다(언리얼 RequestMove).
         * @param[in] Path FindPathSync가 돌려준 경로입니다. 점이 2개 이상이어야 합니다.
         * @param[in] Agent 이 경로를 찾을 때 쓴 에이전트 크기입니다. 막혀서 다시 길을 찾을 때 같은 크기로 찾습니다.
         * @return 따라갈 수 있는 경로면 true, 비었거나 무효면 false이며 그때는 아무것도 바꾸지 않습니다.
         */
        bool RequestMove(const Engine::FNavPathSharedPtr& Path, const Engine::FNavAgentProperties& Agent = {});

        /**
         * @brief 소유 액터 위치에서 Goal까지 길을 찾아 따라가기 시작합니다(언리얼 UAIBlueprintHelperLibrary::SimpleMoveToLocation).
         * @details 에이전트 크기는 소유 액터의 캡슐에서 읽습니다. 길을 못 찾으면 진행 중이던 이동도 멈춥니다(새 클릭이 이전 이동을 취소).
         *          Goal과 길 찾기 결과는 화면 표시(목적지 고리 색)에 쓰도록 남깁니다.
         *          예: 3인칭 컨트롤러가 클릭하면 World.GetHitResultUnderCursor의 Location을 넘깁니다.
         * @param[in] Goal 가고 싶은 월드 위치입니다.
         * @return 경로를 찾아 이동을 시작했으면 true입니다.
         */
        bool SimpleMoveToLocation(const FVector& Goal);

        /**
         * @brief 마지막 SimpleMoveToLocation의 목적지를 반환합니다.
         * @return 아직 요청하지 않았으면 nullopt입니다.
         */
        const std::optional<FVector>& GetMoveGoal() const;

        /**
         * @brief 마지막 SimpleMoveToLocation의 길 찾기 결과를 반환합니다. 목적지에 갈 수 있는지 판단할 때 씁니다.
         * @return 내비 시스템이 없어 길 찾기를 못 했으면 nullopt입니다.
         */
        const std::optional<Engine::FPathFindingResult>& GetMoveGoalQuery() const;

        /**
         * @brief 액터 캡슐 크기로 길 찾기 에이전트를 만듭니다(언리얼 GetNavAgentPropertiesRef가 캡슐에서 복사하는 값).
         * @details 캡슐이 없으면 기본값(반경 0.4m, 키 1.8m)을 씁니다. 예: 반경 0.5m·반높이 1m 캡슐이면 반경 0.5m, 키 2m입니다.
         * @param[in] Actor 캡슐을 찾을 액터입니다.
         * @return 에이전트 크기입니다.
         */
        static Engine::FNavAgentProperties MakeAgentProperties(const Engine::AActor& Actor);

        /** 값이 0 이상이면 내비메시를 구울 때 레벨 입력 대상의 캡슐 크기를 사용하고, 이 값을 오를 수 있는 최대 단차 높이(m)로 적용합니다. */
        UPROPERTY(Edit, Serialize, Category = "Navigation", Name = "OwnerBakeStepHeight")
        float mOwnerBakeStepHeight{-1.0f};

        /**
         * @brief 진행 중인 이동을 멈추고 결과를 Aborted로 남깁니다. 이동 중이 아니면 아무것도 하지 않습니다.
         */
        void AbortMove();

        /**
         * @brief 이번 프레임에 원하는 수평 이동 속도(m/s)를 반환합니다. 이동 중이 아니면 0입니다.
         * @return Z가 0인 속도입니다.
         */
        const FVector& GetMoveVelocity() const;

        /**
         * @brief 현재 상태를 반환합니다.
         * @return Idle 또는 Moving입니다.
         */
        Engine::EPathFollowingStatus GetStatus() const;

        /**
         * @brief 마지막으로 끝난 이동의 결과를 반환합니다.
         * @return 아직 끝난 이동이 없으면 None입니다.
         */
        Engine::EPathFollowingResult GetLastResult() const;

        /**
         * @brief 따라가는 경로를 반환합니다. 화면 표시가 남은 구간을 그릴 때 씁니다.
         * @return 이동 중이 아니면 nullptr입니다.
         */
        const Engine::FNavPathSharedPtr& GetPath() const;

        /**
         * @brief 지금 향하는 코너의 경로 점 번호를 반환합니다. 남은 경로 = 현재 위치 → 이 점 → 끝 점입니다.
         * @return 경로 점 번호이며, 이동 중이 아니면 0입니다.
         */
        Index_t GetNextPathIndex() const;

        /**
         * @brief 코너에 도착했다고 볼 수평 거리(m)를 반환합니다(언리얼 AcceptanceRadius).
         * @return 도착 반경입니다.
         */
        float GetAcceptanceRadius() const;

        /**
         * @brief 코너에 도착했다고 볼 수평 거리(m)를 설정합니다. 보통 캡슐 반경과 같게 둡니다.
         * @param[in] Radius 0보다 큰 유한한 거리입니다.
         * @return 값이 올바르면 true입니다.
         */
        bool SetAcceptanceRadius(float Radius);

        /**
         * @brief 경로를 따라갈 때의 속도(m/s)를 반환합니다.
         * @return 최대 속도입니다.
         */
        float GetMaxSpeed() const;

        /**
         * @brief 경로를 따라갈 때의 속도(m/s)를 설정합니다.
         * @param[in] Speed 0보다 큰 유한한 속도입니다.
         * @return 값이 올바르면 true입니다.
         */
        bool SetMaxSpeed(float Speed);

    private:
        /**
         * @brief 같은 액터에서 경로 요청을 받을 이동 컴포넌트를 찾습니다(언리얼 NavMovementInterface).
         * @return 없으면 nullptr입니다.
         */
        Engine::UNavMovementComponent* FindNavMovement() const;

        /**
         * @brief 막혔을 때 지금 위치에서 같은 목적지까지 길을 한 번 다시 찾아 갈아탑니다.
         * @param[in] Location 지금 액터 위치입니다.
         * @return 새 경로로 바꿨으면 true, 이미 한 번 다시 찾았거나 길이 없으면 false입니다.
         */
        bool TryRepath(const FVector& Location);

        /**
         * @brief 이동을 끝내고 결과를 남깁니다.
         * @param[in] Result 끝난 이유입니다.
         */
        void Finish(Engine::EPathFollowingResult Result);

    private:
        /**
         * @brief 코너에 도착했다고 볼 수평 거리(m)입니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Path Following", Getter = GetAcceptanceRadius, Setter = SetAcceptanceRadius)
        float mAcceptanceRadius{0.4f};

        /**
         * @brief 경로를 따라갈 때의 속도(m/s)입니다. 3인칭 컨트롤러의 기본 걷기 속도와 같습니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Path Following", Getter = GetMaxSpeed, Setter = SetMaxSpeed)
        float mMaxSpeed{3.5f};

        /**
         * @brief 따라가는 경로입니다. 내비 시스템이 재빌드하면 mUpToDate가 false가 됩니다.
         */
        Engine::FNavPathSharedPtr mPath{};

        /**
         * @brief 지금 향하는 코너의 경로 점 번호입니다. 0번은 출발점이라 1부터 시작합니다.
         */
        Index_t mNextPathIndex{};

        /**
         * @brief 현재 상태입니다.
         */
        Engine::EPathFollowingStatus mStatus{Engine::EPathFollowingStatus::Idle};

        /**
         * @brief 마지막으로 끝난 이동의 결과입니다.
         */
        Engine::EPathFollowingResult mLastResult{Engine::EPathFollowingResult::None};

        /**
         * @brief 이번 프레임에 원하는 수평 속도입니다.
         */
        FVector mMoveVelocity{};

        /**
         * @brief 막힘 검사 구간을 시작한 위치입니다. 구간이 끝날 때 이 위치에서 얼마나 움직였는지 봅니다.
         */
        FVector mBlockCheckLocation{};

        /**
         * @brief 막힘 검사 구간이 시작된 뒤 흐른 시간(초)입니다. 음수이면 아직 시작 위치를 잡지 않았습니다.
         */
        float mBlockCheckElapsed{-1.0f};

        /**
         * @brief 경로를 찾을 때 쓴 에이전트 크기입니다. 다시 찾을 때 그대로 씁니다.
         */
        Engine::FNavAgentProperties mAgent{};

        /**
         * @brief 이번 요청에서 막혀 이미 한 번 다시 찾았는지입니다. 두 번째 막힘은 Blocked로 끝냅니다.
         */
        bool bRepathed{};

        /**
         * @brief 마지막 SimpleMoveToLocation의 목적지입니다.
         */
        std::optional<FVector> mMoveGoal{};

        /**
         * @brief 마지막 SimpleMoveToLocation의 길 찾기 결과입니다.
         */
        std::optional<Engine::FPathFindingResult> mMoveGoalQuery{};
    };

}
