/**
 * @file UNavMovementComponent.cpp
 * @brief 경로 따라가기가 넘긴 속도를 저장합니다.
 * @ingroup Engine
 */

#include "Engine/Component/UNavMovementComponent.h"

namespace Engine {

    void UNavMovementComponent::RequestDirectMove(const FVector& MoveVelocity) {
        SetVelocity(MoveVelocity);
    }

}
