/**
 * @file UNavMovementComponent.h
 * @brief 길찾기 결과를 받아 움직이는 이동 컴포넌트의 공통 부모입니다.
 * @ingroup Engine
 */

#pragma once

#include "Engine/AI/FNavAgentProperties.h"
#include "Engine/Component/UMovementComponent.h"
#include "UNavMovementComponent.generated.h"

namespace Engine {

    /**
     * @brief 에이전트 크기를 들고, 경로 따라가기가 넘겨준 속도를 받는 이동 컴포넌트입니다.
     * @details 길찾기 쪽은 "어느 방향으로 얼마나 빠르게"만 넘기고, 실제로 움직이는 방법은 자식 클래스가 정합니다.
     */
    UCLASS(Abstract)
    class UNavMovementComponent : public Engine::UMovementComponent {
        GENERATED_BODY()

    public:
        /**
         * @brief 경로 따라가기가 원하는 속도(방향 × 속력, m/s)를 받습니다.
         * @details 기본 구현은 속도를 그대로 저장합니다. 가속·마찰이 필요한 자식 클래스가 덮어씁니다.
         */
        virtual void RequestDirectMove(const FVector& MoveVelocity);

        /** @brief 이 컴포넌트가 움직이는 에이전트의 크기·등반 능력을 반환합니다. */
        const Engine::FNavAgentProperties& GetNavAgentProperties() const { return mNavAgentProps; }

        /** @brief 에이전트 속성을 수정할 수 있게 반환합니다. */
        Engine::FNavAgentProperties& GetNavAgentProperties() { return mNavAgentProps; }

    protected:
        /** @brief NavMesh 빌드와 같은 값을 써야 하는 에이전트 크기·등반 능력입니다. */
        Engine::FNavAgentProperties mNavAgentProps{};
    };

}
