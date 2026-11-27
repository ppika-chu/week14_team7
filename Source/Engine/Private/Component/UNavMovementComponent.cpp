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

    void UNavMovementComponent::Tick(float DeltaTime) {
        Engine::UMovementComponent::Tick(DeltaTime);

        Engine::USceneComponent* Component{GetUpdatedComponent()};

        if (mHasRequestedVelocity && Component != nullptr && DeltaTime > 0.0f) {
            // 평지 가정 스텁: Z는 바꾸지 않습니다.
            const FVector Planar{mRequestedVelocity.x, mRequestedVelocity.y, 0.0f};

            SetVelocity(Planar);
            MoveUpdatedComponent(Planar * DeltaTime, Component->GetTransform().mRotation);
        } else {
            SetVelocity({});
        }

        // 요청 속도는 한 번 쓰고 지웁니다.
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
