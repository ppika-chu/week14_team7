/**
 * @file UNavMovementComponent.cpp
 * @brief 이동 요청 저장·소비 스텁과 캡슐에서 에이전트 속성을 복사하는 동작을 구현합니다.
 * @ingroup Engine
 */

#include "Engine/Component/UNavMovementComponent.h"
#include "CoreUObject/Reflection/Cast.h"
#include "Engine/AActor.h"
#include "Engine/Component/UCapsuleComponent.h"
#include "Engine/Component/USceneComponent.h"

namespace Engine {

    void UNavMovementComponent::RequestDirectMove(const FVector& MoveVelocity, bool) {
        mRequestedVelocity = MoveVelocity;
        mHasRequestedVelocity = true;
    }

    void UNavMovementComponent::StopMovementImmediately() {
        mRequestedVelocity = {};
        mHasRequestedVelocity = false;

        Engine::UMovementComponent::StopMovementImmediately();
    }

    void UNavMovementComponent::UpdateNavAgent(const Engine::UCapsuleComponent& Capsule) {
        mNavAgentProps.mAgentRadius = Capsule.GetScaledCapsuleRadius().GetBase();
        mNavAgentProps.mAgentHeight = Capsule.GetScaledCapsuleHalfHeight().GetBase() * 2.0f;
    }

    const Engine::FNavAgentProperties& UNavMovementComponent::GetNavAgentPropertiesRef() const {
        return mNavAgentProps;
    }

    Engine::FNavAgentProperties& UNavMovementComponent::GetNavAgentPropertiesRef() {
        return mNavAgentProps;
    }

    bool UNavMovementComponent::HasRequestedVelocity() const {
        return mHasRequestedVelocity;
    }

    const FVector& UNavMovementComponent::GetRequestedVelocity() const {
        return mRequestedVelocity;
    }

    void UNavMovementComponent::ClearRequestedVelocity() {
        mRequestedVelocity = {};
        mHasRequestedVelocity = false;
    }

    void UNavMovementComponent::OnRegister() {
        if (const Engine::AActor* Owner{GetOwner()}) {
            for (const auto& Candidate : Owner->GetComponents()) {
                if (const auto* Capsule{CoreUObject::Cast<Engine::UCapsuleComponent>(Candidate.get())}) {
                    UpdateNavAgent(*Capsule);

                    break;
                }
            }
        }
    }

}
