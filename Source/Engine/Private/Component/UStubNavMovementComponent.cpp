/**
 * @file UStubNavMovementComponent.cpp
 * @brief 입력·요청 속도 합치기와 지형 높이 맞추기를 구현합니다.
 * @ingroup Engine
 */

#include "Engine/Component/UStubNavMovementComponent.h"
#include "CoreUObject/Reflection/Cast.h"
#include "Engine/AActor.h"
#include "Engine/ULevel.h"
#include "Engine/UWorld.h"
#include "Engine/Component/UCapsuleComponent.h"
#include "Engine/Component/USceneComponent.h"
#include "Engine/Landscape/ALandscape.h"

#include <cmath>
#include <optional>

namespace Engine {

    namespace {

        /**
         * @brief XY 길이가 MaxLength를 넘으면 MaxLength로 줄입니다. 넘지 않으면 그대로입니다(정규화가 아니라 제한).
         */
        FVector ClampPlanar(const FVector& Vector, float MaxLength) {
            const FVector Planar{Vector.x, Vector.y, 0.0f};
            const float Length{std::sqrt(Planar.x * Planar.x + Planar.y * Planar.y)};

            if (Length <= MaxLength || Length <= 0.0f) {
                return Planar;
            }

            return Planar * (MaxLength / Length);
        }

    }

    void UStubNavMovementComponent::Tick(float DeltaTime) {
        Engine::UPawnMovementComponent::Tick(DeltaTime);

        // 입력은 매 틱 꺼내야 다음 틱에 쌓이지 않습니다. 요청도 한 번 쓰고 지웁니다.
        const FVector InputVelocity{ClampPlanar(ConsumeInputVector(), 1.0f) * mMaxSpeed};
        const FVector RequestVelocity{HasRequestedVelocity() ? ClampPlanar(GetRequestedVelocity(), mMaxSpeed) : FVector{}};
        ClearRequestedVelocity();

        Engine::USceneComponent* Component{GetUpdatedComponent()};

        if (Component == nullptr || !(DeltaTime > 0.0f)) {
            SetVelocity({});

            return;
        }

        const FVector Velocity{ClampPlanar(InputVelocity + RequestVelocity, mMaxSpeed)};
        const FVector Current{Component->GetTransform().mLocation};
        FVector Target{Current + Velocity * DeltaTime};

        if (Engine::ALandscape* Landscape{FindLandscape()}) {
            const std::optional<float> Ground{Landscape->GetHeightAtLocation(Target)};

            if (!Ground) {
                // 지형 밖으로 나가는 이동은 막습니다. 진짜 낙하는 C2의 Falling이 맡습니다.
                SetVelocity({});

                return;
            }

            const auto* Capsule{CoreUObject::Cast<Engine::UCapsuleComponent>(Component)};
            const float HalfHeight{Capsule != nullptr ? Capsule->GetScaledCapsuleHalfHeight().GetBase() : 0.0f};
            Target.z = *Ground + HalfHeight;
        }

        // 속도에는 XY만 둡니다. Z는 지형에 맞춰 바로 대입하므로 적분한 값이 아닙니다.
        SetVelocity(Velocity);
        MoveUpdatedComponent(Target - Current, Component->GetTransform().mRotation);
    }

    float UStubNavMovementComponent::GetMaxSpeed() const {
        return mMaxSpeed;
    }

    bool UStubNavMovementComponent::SetMaxSpeed(float MaxSpeed) {
        if (!std::isfinite(MaxSpeed) || MaxSpeed < 0.0f) {
            return false;
        }

        mMaxSpeed = MaxSpeed;

        return true;
    }

    Engine::ALandscape* UStubNavMovementComponent::FindLandscape() {
        if (Engine::ALandscape* Cached{mLandscape.Get()}; Cached != nullptr && !Cached->IsPendingDestroy()) {
            return Cached;
        }

        mLandscape.Reset();

        const Engine::AActor* Owner{GetOwner()};
        const Engine::UWorld* World{Owner != nullptr ? Owner->GetWorld() : nullptr};

        if (World == nullptr || World->GetPersistentLevel() == nullptr) {
            return nullptr;
        }

        for (const auto& Actor : World->GetPersistentLevel()->GetActors()) {
            if (auto* Landscape{CoreUObject::Cast<Engine::ALandscape>(Actor.get())}; Landscape != nullptr && !Landscape->IsPendingDestroy()) {
                mLandscape = Landscape;

                return Landscape;
            }
        }

        return nullptr;
    }

}
