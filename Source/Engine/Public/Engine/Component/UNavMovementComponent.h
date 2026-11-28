/**
 * @file UNavMovementComponent.h
 * @brief 길 찾기의 이동 요청을 받는 공통 창구와 에이전트 속성을 제공합니다.
 * @ingroup Engine
 * 규약 (Day 3부터는 4명 합의 없이 수정하지 않습니다)
 * - 계층은 언리얼과 같이 UMovementComponent → UNavMovementComponent → UPawnMovementComponent입니다.
 * - 요청 속도는 매 틱 한 번 쓰고 지웁니다. 요청이 끊기면 다음 틱부터 움직이지 않습니다.
 * - 이 클래스의 Tick은 캐릭터 이동(C)이 나오기 전까지 쓰는 스텁입니다. 평지를 가정해 XY만 움직이고 Z는 바꾸지 않습니다.
 * - NavAgentProps의 반경·높이는 OnRegister에서, 그리고 캡슐의 반경·반높이가 편집될 때 캡슐에서 복사합니다.
 */

#pragma once

#include "Core/Math/FVector.h"
#include "Engine/Component/UMovementComponent.h"
#include "Engine/AI/Navigation/FNavAgentProperties.h"
#include "UNavMovementComponent.generated.h"

namespace Engine {

    class UCapsuleComponent;

    /**
     * @brief 길 찾기의 이동 요청을 받는 공통 창구와 에이전트 속성을 제공합니다.
     * @ingroup Engine
     */
    UCLASS()
    class UNavMovementComponent : public Engine::UMovementComponent {
        GENERATED_BODY()

    public:
        /**
         * @brief 이번 틱에 사용할 월드 속도를 요청합니다. 다음 틱 갱신이 끝나면 요청은 지워집니다.
         * @param[in] MoveVelocity 요청하는 월드 속도(m/s)입니다.
         * @param[in] ForceMaxSpeed 최대 속도로 움직일지 여부입니다. 스텁은 최대 속도가 없어 사용하지 않습니다.
         */
        virtual void RequestDirectMove(const FVector& MoveVelocity, bool ForceMaxSpeed);

        /**
         * @brief 남아 있는 이동 요청을 지우고 현재 속도를 0으로 만듭니다.
         */
        void StopMovementImmediately() override;

        /**
         * @brief 캡슐의 월드 스케일 반경과 전체 높이를 에이전트 속성에 복사합니다.
         * @param[in] Capsule 원천이 되는 캡슐 컴포넌트입니다.
         */
        void UpdateNavAgent(const Engine::UCapsuleComponent& Capsule);

        /**
         * @brief 에이전트 속성을 반환합니다.
         * @return 이 컴포넌트가 보유한 에이전트 속성의 참조입니다.
         */
        const Engine::FNavAgentProperties& GetNavAgentPropertiesRef() const;

        /**
         * @brief 수정 가능한 에이전트 속성을 반환합니다.
         * @return 이 컴포넌트가 보유한 에이전트 속성의 참조입니다.
         */
        Engine::FNavAgentProperties& GetNavAgentPropertiesRef();

        /**
         * @brief 요청 속도가 있으면 XY로 속도 × DeltaTime만큼 이동하고 요청을 지웁니다.
         * @param[in] DeltaTime 초 단위 시간 간격입니다.
         */
        void Tick(float DeltaTime) override;

    private:
        /**
         * @brief 소유 액터에서 캡슐을 찾으면 에이전트 속성을 복사합니다.
         */
        void OnRegister() override;

        /**
         * @brief 길 찾기와 이동이 함께 가정하는 에이전트 속성입니다.
         */
        Engine::FNavAgentProperties mNavAgentProps{};

        /**
         * @brief 마지막으로 요청받은 월드 속도(m/s)입니다.
         */
        FVector mRequestedVelocity{};

        /**
         * @brief 이번 틱에 처리할 요청이 있는지 여부입니다.
         */
        bool mHasRequestedVelocity{};
    };

}
