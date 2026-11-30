/**
 * @file UCharacterMovementComponent.cpp
 * @brief Falling 모드(중력, 평균 속도 적분, sweep 착지, 미끄러짐과 slope boosting 방지)를 구현합니다.
 * @ingroup Engine
 */

#include "Engine/Component/UCharacterMovementComponent.h"
#include "Engine/Collision/FHitResult.h"
#include "Engine/Component/USceneComponent.h"
#include "Engine/AActor.h"
#include "Engine/UWorld.h"
#include "PhysicsRuntime/FPhysicsRuntime.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace Engine {

    namespace {

        /** @brief 아주 작은 길이·각도 비교용 값입니다(언리얼 UE_KINDA_SMALL_NUMBER). */
        constexpr float KindaSmallNumber{1.0e-4f};

        /** @brief XY 길이가 MaxLength를 넘으면 그 길이로 줄입니다. Z는 그대로 둡니다. */
        FVector ClampHorizontal(const FVector& Vector, float MaxLength) {
            const float Length{std::sqrt(Vector.x * Vector.x + Vector.y * Vector.y)};

            if (Length <= MaxLength || Length <= 0.0f) {
                return Vector;
            }

            const float Scale{MaxLength / Length};

            return FVector{Vector.x * Scale, Vector.y * Scale, Vector.z};
        }

    }

    void UCharacterMovementComponent::Tick(float DeltaTime) {
        Engine::UPawnMovementComponent::Tick(DeltaTime);

        // 입력은 매 틱 꺼내야 쌓이지 않습니다. 경로 요청은 C2-2(Walking)에서 씁니다.
        FVector Input{ConsumeInputVector()};
        Input.z = 0.0f;
        Input = ClampHorizontal(Input, 1.0f);
        ClearRequestedVelocity();

        if (GetUpdatedComponent() == nullptr || !(DeltaTime > 0.0f)) {
            return;
        }

        switch (mMovementMode) {
        case Engine::EMovementMode::Falling:
            PhysFalling(DeltaTime, Input);
            break;

        case Engine::EMovementMode::Walking:
            // C2-2에서 PhysWalking을 채웁니다. 지금은 착지한 자리에 멈춥니다.
            SetVelocity({});
            break;
        }
    }

    Engine::EMovementMode UCharacterMovementComponent::GetMovementMode() const {
        return mMovementMode;
    }

    void UCharacterMovementComponent::SetMovementMode(Engine::EMovementMode Mode) {
        mMovementMode = Mode;
    }

    float UCharacterMovementComponent::GetWalkableFloorAngle() const {
        return mWalkableFloorAngle;
    }

    bool UCharacterMovementComponent::SetWalkableFloorAngle(float Angle) {
        if (!std::isfinite(Angle)) {
            return false;
        }

        mWalkableFloorAngle = std::clamp(Angle, 0.0f, 90.0f);
        mWalkableFloorZ = std::cos(mWalkableFloorAngle * std::numbers::pi_v<float> / 180.0f);

        return true;
    }

    bool UCharacterMovementComponent::IsWalkable(const Engine::FHitResult& Hit) const {
        if (!Hit.mBlockingHit || Hit.mStartPenetrating) {
            return false;
        }

        // 수직 면은 절대 걷지 않습니다(언리얼 :6993). 그다음 경사 문턱값과 비교합니다(:7018).
        return Hit.mImpactNormal.z >= KindaSmallNumber && Hit.mImpactNormal.z >= mWalkableFloorZ;
    }

    FVector UCharacterMovementComponent::GetGravity() const {
        const Engine::AActor* Owner{GetOwner()};
        const Engine::UWorld* World{Owner != nullptr ? Owner->GetWorld() : nullptr};
        const PhysicsRuntime::FPhysicsRuntime* Runtime{World != nullptr ? World->GetPhysicsRuntime() : nullptr};

        return Runtime != nullptr ? Runtime->GetSettings().mGravity : FVector{0.0f, 0.0f, -9.81f};
    }

    void UCharacterMovementComponent::PhysFalling(float DeltaTime, const FVector& InputDirection) {
        Engine::USceneComponent* Component{GetUpdatedComponent()};
        const FQuat Rotation{Component->GetTransform().mRotation};
        const FVector OldLocation{Component->GetTransform().mLocation};
        const FVector OldVelocity{GetVelocity()};

        // 1~2. 공중 입력(최대 가속도 × 0.05)과 중력으로 새 속도. 수평은 걷기 최고 속력, 낙하는 종단 속도로 자릅니다.
        const FVector AirAcceleration{InputDirection * (mMaxAcceleration * mAirControl)};
        FVector Velocity{OldVelocity + (AirAcceleration + GetGravity()) * DeltaTime};
        Velocity = ClampHorizontal(Velocity, mMaxWalkSpeed);
        Velocity.z = std::max(Velocity.z, -mTerminalVelocity);

        // 3. 평균 속도로 이동량을 정합니다(언리얼 :5019). 등가속도에서는 정확한 낙하 거리와 같습니다.
        const FVector Delta{(OldVelocity + Velocity) * (0.5f * DeltaTime)};

        // 4. sweep으로 옮깁니다. 막히면 Hit에 시각(mTime)과 면 노멀이 들어옵니다.
        Engine::FHitResult Hit{};
        SafeMoveUpdatedComponent(Delta, Rotation, true, Hit);

        if (!Hit.mBlockingHit) {
            SetVelocity(Velocity);

            return;
        }

        // 5-a. 걸을 수 있는 면이면 착지합니다. 남은 시간 (1 − mTime)·dt는 C2-2의 Walking이 쓸 몫입니다.
        if (IsWalkable(Hit)) {
            Velocity.z = 0.0f;
            SetVelocity(Velocity);
            SetMovementMode(Engine::EMovementMode::Walking);

            return;
        }

        // 5-b. 벽이나 가파른 사면: Falling을 유지하고 남은 이동을 면을 따라 미끄러뜨립니다.
        const float Remaining{1.0f - std::clamp(Hit.mTime, 0.0f, 1.0f)};
        const float RemainingTime{Remaining * DeltaTime};
        const FVector Slide{ComputeSlideVector(Delta, Remaining, Hit.mNormal)};

        // 다음 프레임 속도는 계산한 미끄러짐 이동량 ÷ 남은 시간입니다(언리얼 :5122-5136).
        // 실제 이동량으로 정하면 1 cm 물러나기 때문에 속도가 매 프레임 깎여 사면에서 쌓이지 않습니다.
        // 남은 시간이 거의 없으면(프레임 끝에서 막힘) 속도를 면 위로 투영해 씁니다.
        FVector NewVelocity{};

        if (RemainingTime > KindaSmallNumber) {
            NewVelocity = Slide * (1.0f / RemainingTime);
        } else {
            NewVelocity = Velocity - Hit.mNormal * Velocity.Dot(Hit.mNormal);
        }

        // 원래 이동과 같은 쪽으로 미끄러질 때만 옮깁니다(언리얼 :5139 (Delta | Adjusted) > 0).
        if (!Slide.IsNearlyZero() && Slide.Dot(Delta) > 0.0f) {
            Engine::FHitResult SlideHit{};
            SafeMoveUpdatedComponent(Slide, Rotation, true, SlideHit);

            // 미끄러지다 걸을 수 있는 면에 닿으면 착지합니다.
            if (SlideHit.mBlockingHit && IsWalkable(SlideHit)) {
                NewVelocity.z = 0.0f;
                SetVelocity(NewVelocity);
                SetMovementMode(Engine::EMovementMode::Walking);

                return;
            }
        }

        SetVelocity(NewVelocity);
    }

    FVector UCharacterMovementComponent::ComputeSlideVector(const FVector& Delta, float Time, const FVector& Normal) const {
        // 면을 뚫는 성분 (Delta·n)n을 빼고 남은 비율만큼만 씁니다.
        const FVector Slide{(Delta - Normal * Delta.Dot(Normal)) * Time};

        return mMovementMode == Engine::EMovementMode::Falling ? HandleSlopeBoosting(Slide, Delta, Time, Normal) : Slide;
    }

    FVector UCharacterMovementComponent::HandleSlopeBoosting(const FVector& SlideResult, const FVector& Delta, float Time, const FVector& Normal) const {
        FVector Result{SlideResult};

        if (Result.z <= 0.0f) {
            return Result;
        }

        // 원래 가려던 높이보다 더 올라가면 안 됩니다.
        const float ZLimit{Delta.z * Time};

        if (Result.z - ZLimit <= KindaSmallNumber) {
            return Result;
        }

        if (ZLimit > 0.0f) {
            // 방향을 바꾸지 않도록 Z만이 아니라 벡터 전체를 줄입니다.
            Result = Result * (ZLimit / Result.z);
        } else {
            // 아래로 가던 이동이 위로 꺾였으므로 위쪽 꺾임을 없앱니다.
            Result = FVector{};
        }

        // 줄인 나머지는 수평으로, 면의 수평 노멀에 평행하지 않게(면을 따라) 붙입니다.
        const FVector Remainder{SlideResult - Result};
        const FVector RemainderXY{Remainder.x, Remainder.y, 0.0f};
        FVector NormalXY{Normal.x, Normal.y, 0.0f};
        const float NormalXYLength{std::sqrt(NormalXY.x * NormalXY.x + NormalXY.y * NormalXY.y)};

        if (NormalXYLength > KindaSmallNumber) {
            NormalXY = NormalXY * (1.0f / NormalXYLength);
            Result = Result + (RemainderXY - NormalXY * RemainderXY.Dot(NormalXY));
        }

        return Result;
    }

}
