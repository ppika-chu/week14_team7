/**
 * @file UCharacterMovementComponent.cpp
 * @brief Falling 모드(중력, 평균 속도 적분, sweep 착지, 미끄러짐과 slope boosting 방지)와
 *        Walking 모드(가속·제동, 경사에 맞춘 이동, 바닥 찾기와 바닥 간격 유지)를 구현합니다.
 * @ingroup Engine
 */

#include "Engine/Component/UCharacterMovementComponent.h"
#include "Engine/Collision/FHitResult.h"
#include "Engine/Component/USceneComponent.h"
#include "Engine/AActor.h"
#include "Engine/UWorld.h"
#include "Engine/Component/UPrimitiveComponent.h"
#include "Engine/Component/UCapsuleComponent.h"
#include "CoreUObject/Reflection/Cast.h"
#include "PhysicsRuntime/FBodyInstance.h"
#include "PhysicsRuntime/FPhysicsRuntime.h"
#include "PhysicsRuntime/FPhysicsScene.h"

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

        // 입력과 경로 요청은 매 틱 한 번 꺼내 쓰고 지웁니다.
        FVector Input{ConsumeInputVector()};
        Input.z = 0.0f;
        Input = ClampHorizontal(Input, 1.0f);
        const bool HasRequest{HasRequestedVelocity()};
        const FVector Request{HasRequest ? GetRequestedVelocity() : FVector{}};
        ClearRequestedVelocity();

        if (GetUpdatedComponent() == nullptr || !(DeltaTime > 0.0f)) {
            return;
        }

        switch (mMovementMode) {
        case Engine::EMovementMode::Falling:
            PhysFalling(DeltaTime, Input);
            break;

        case Engine::EMovementMode::Walking:
            PhysWalking(DeltaTime, Input, HasRequest, Request);
            break;
        }
    }

    void UCharacterMovementComponent::CalcWalkingVelocity(float DeltaTime, const FVector& InputDirection, bool HasRequest, const FVector& Request) {
        FVector Velocity{GetVelocity()};
        Velocity.z = 0.0f;

        const FVector Acceleration{InputDirection * mMaxAcceleration};
        const bool ZeroAcceleration{Acceleration.IsNearlyZero()};

        // 경로 요청: 요청 속도(최고 속력으로 제한)로 최대 가속도만큼 다가갑니다(언리얼 ApplyRequestedMove, bRequestedMoveUseAcceleration).
        FVector RequestAcceleration{};
        float RequestSpeed{};

        if (HasRequest) {
            FVector Target{ClampHorizontal(FVector{Request.x, Request.y, 0.0f}, mMaxWalkSpeed)};
            RequestSpeed = std::sqrt(Target.x * Target.x + Target.y * Target.y);
            RequestAcceleration = ClampHorizontal((Target - Velocity) * (1.0f / DeltaTime), mMaxAcceleration);
        }

        const bool ZeroRequest{RequestAcceleration.IsNearlyZero()};
        const float Speed{std::sqrt(Velocity.x * Velocity.x + Velocity.y * Velocity.y)};

        // 최고 속력 초과는 1% 여유를 두고 판정합니다(언리얼 IsExceedingMaxSpeed). 속도를 실제 이동 ÷ dt로 정하면 위치의 float 오차로
        // 6 m/s가 6.0002 m/s처럼 나오는데, 여유가 없으면 그때마다 제동이 걸려 한 프레임에 약 1.9 m/s씩 깎입니다.
        const bool VelocityOverMax{Speed * Speed > mMaxWalkSpeed * mMaxWalkSpeed * 1.01f};

        // 입력도 요청도 없거나 최고 속력을 넘으면 제동합니다(언리얼 CalcVelocity, ApplyVelocityBraking).
        if ((ZeroAcceleration && ZeroRequest) || VelocityOverMax) {
            const FVector OldVelocity{Velocity};
            const float Friction{mGroundFriction * mBrakingFrictionFactor};
            const FVector Direction{Speed > 0.0f ? Velocity * (1.0f / Speed) : FVector{}};
            const FVector ReverseAcceleration{Direction * -mBrakingDecelerationWalking};
            float Remaining{DeltaTime};

            // 낮은 프레임률에서도 같은 결과가 나도록 1/33 s(언리얼 BrakingSubStepTime 기본값) 단위로 나눠 계산합니다.
            constexpr float MaxTimeStep{1.0f / 33.0f};

            while (Remaining > 1.0e-6f) {
                const float Step{Remaining > MaxTimeStep ? std::min(MaxTimeStep, Remaining * 0.5f) : Remaining};
                Remaining -= Step;
                Velocity = Velocity + (Velocity * -Friction + ReverseAcceleration) * Step;

                // 방향이 뒤집히면 멈춘 것입니다.
                if (Velocity.Dot(OldVelocity) <= 0.0f) {
                    Velocity = FVector{};
                    break;
                }
            }

            // 최고 속력을 넘은 채 입력 쪽으로 가고 있었다면, 제동이 최고 속력 아래로 낮추지 않게 합니다(언리얼 CalcVelocity).
            if (VelocityOverMax && Velocity.LengthSquared() < mMaxWalkSpeed * mMaxWalkSpeed && Acceleration.Dot(OldVelocity) > 0.0f) {
                Velocity = OldVelocity * (mMaxWalkSpeed / Speed);
            }

            if (ZeroAcceleration && ZeroRequest && Velocity.LengthSquared() < 1.0e-4f) {
                Velocity = FVector{};
            }
        }

        // 입력 가속(방향 전환 마찰은 나중에 넣습니다).
        if (!ZeroAcceleration) {
            Velocity = ClampHorizontal(Velocity + Acceleration * DeltaTime, mMaxWalkSpeed);
        }

        if (!ZeroRequest) {
            Velocity = ClampHorizontal(Velocity + RequestAcceleration * DeltaTime, std::max(RequestSpeed, ZeroAcceleration ? 0.0f : mMaxWalkSpeed));
        }

        Velocity.z = 0.0f;
        SetVelocity(Velocity);
    }

    FVector UCharacterMovementComponent::ComputeGroundMovementDelta(const FVector& Delta, const FVector& FloorNormal) const {
        // 수평 이동량은 그대로 두고, 이동한 점이 면 위에 있도록 Z만 맞춥니다: n·Δ = 0 → Δz = −(n_x Δx + n_y Δy) / n_z (언리얼 ComputeGroundMovementDelta).
        if (FloorNormal.z < 1.0f - KindaSmallNumber && FloorNormal.z >= mWalkableFloorZ) {
            return FVector{Delta.x, Delta.y, -(FloorNormal.x * Delta.x + FloorNormal.y * Delta.y) / FloorNormal.z};
        }

        return Delta;
    }

    bool UCharacterMovementComponent::IsWithinEdgeTolerance(const FVector& CapsuleLocation, const FVector& TestImpactPoint, float CapsuleRadius) const {
        const float DeltaX{TestImpactPoint.x - CapsuleLocation.x};
        const float DeltaY{TestImpactPoint.y - CapsuleLocation.y};
        const float ReducedRadius{std::max(SweepEdgeRejectDistance + KindaSmallNumber, CapsuleRadius - SweepEdgeRejectDistance)};

        return DeltaX * DeltaX + DeltaY * DeltaY < ReducedRadius * ReducedRadius;
    }

    bool UCharacterMovementComponent::FindFloor(float& OutFloorDistance, FVector& OutFloorNormal) const {
        const auto* Capsule{CoreUObject::Cast<Engine::UCapsuleComponent>(static_cast<const CoreUObject::UObject*>(GetUpdatedPrimitive()))};

        if (Capsule == nullptr || !Capsule->GetBodyInstance().IsValidBodyInstance()) {
            return false;
        }

        const PhysicsRuntime::FBodyInstance& Body{Capsule->GetBodyInstance()};
        const Engine::AActor* Owner{GetOwner()};
        const PhysicsRuntime::FIgnoreBodyPredicate IgnoreOwn{[Owner](const PhysicsRuntime::FBodyInstance& Other) {
            const Engine::UPrimitiveComponent* Component{Other.GetOwnerComponent()};
            return Component != nullptr && Component->GetOwner() == Owner;
        }};

        const FVector CapsuleLocation{Capsule->GetTransform().mLocation};
        const float PawnRadius{Capsule->GetScaledCapsuleRadius().GetBase()};
        const float PawnHalfHeight{Capsule->GetScaledCapsuleHalfHeight().GetBase()};

        // 걷는 중에는 아래로 max(2.4 cm, 계단 높이 + 2.4 cm)까지 봅니다(언리얼 FindFloor).
        const float SweepDistance{std::max(MaxFloorDist, mMaxStepHeight + MaxFloorDist)};

        // 1. 시작부터 바닥면에 걸리지 않도록 키를 줄인 캡슐을, 줄인 만큼 더 길게 씁니다(언리얼 ComputeFloorDist).
        constexpr float ShrinkScale{0.9f};
        constexpr float ShrinkScaleOverlap{0.1f};
        float ShrinkHeight{(PawnHalfHeight - PawnRadius) * (1.0f - ShrinkScale)};
        float TraceDistance{SweepDistance + ShrinkHeight};
        float SweepRadius{PawnRadius};
        PhysicsRuntime::FBodySweepHit Hit{};

        if (!Body.SweepCapsule(FVector{0.0f, 0.0f, -TraceDistance}, Core::FLength::FromBase(SweepRadius), Core::FLength::FromBase(PawnHalfHeight - ShrinkHeight), Hit, IgnoreOwn)) {
            return false;
        }

        // 2. 충돌점이 캡슐 가장자리(반경 − 0.15 cm 밖)면 옆 물체나 모서리 끝을 스친 것입니다.
        //    반경을 0.15 cm 줄이고 키를 더 줄인 캡슐로 다시 씁니다. 예: 반경 0.4 m 캡슐이 모서리를 0.399 m 지나면, 0.3985 m 캡슐은 모서리를 비켜 갑니다.
        if (Hit.mStartPenetrating || !IsWithinEdgeTolerance(CapsuleLocation, Hit.mImpactPoint, SweepRadius)) {
            SweepRadius = std::max(0.0f, SweepRadius - SweepEdgeRejectDistance - KindaSmallNumber);

            if (SweepRadius > KindaSmallNumber) {
                ShrinkHeight = (PawnHalfHeight - PawnRadius) * (1.0f - ShrinkScaleOverlap);
                TraceDistance = SweepDistance + ShrinkHeight;
                const float HalfHeight{std::max(PawnHalfHeight - ShrinkHeight, SweepRadius)};
                Hit = {};

                if (!Body.SweepCapsule(FVector{0.0f, 0.0f, -TraceDistance}, Core::FLength::FromBase(SweepRadius), Core::FLength::FromBase(HalfHeight), Hit, IgnoreOwn)) {
                    return false;
                }
            }
        }

        // 3. 면 법선으로 걸을 수 있는지 보고, 줄인 키만큼 뺀 거리가 쓸어 본 거리 이내면 바닥입니다.
        //    음수 거리는 바닥에 살짝 파묻힌 것이며, 간격 맞추기에서 위로 빠져나옵니다.
        //    시작부터 겹친 경우 언리얼은 바닥으로 치지 않고 겹침 풀기(ResolvePenetration)를 따로 합니다.
        //    겹침 풀기는 아직 없으므로 이전처럼 거리 0인 바닥으로 둡니다.
        const float MaxPenetrationAdjust{std::max(MaxFloorDist, PawnRadius)};
        const bool SweepWalkable{Hit.mImpactNormal.z >= KindaSmallNumber && Hit.mImpactNormal.z >= mWalkableFloorZ};
        const float FloorDistance{Hit.mStartPenetrating ? 0.0f : std::max(-MaxPenetrationAdjust, Hit.mDistance.GetBase() - ShrinkHeight)};

        if (SweepWalkable && FloorDistance <= SweepDistance) {
            OutFloorDistance = FloorDistance;
            OutFloorNormal = Hit.mImpactNormal;

            return true;
        }

        // 4. 캡슐 sweep이 걸을 수 없는 면에 먼저 닿았으면, 캡슐 중심에서 아래로 선을 쏴 바로 밑 바닥을 다시 봅니다(언리얼 ComputeFloorDist의 line trace).
        //    예: 60° 사면 밑에 서면 아래 반구가 중심에서 수평 0.346 m 떨어진 사면에 먼저 닿지만, 중심 밑 평지는 2.15 cm 아래에 있습니다.
        //    선은 캡슐 바닥보다 반키만큼 위(중심)에서 시작하므로 결과 거리에서 반키를 뺍니다.
        //    언리얼 AdjustFloorHeight가 선 검사 결과일 때 쓰는 예외(걸을 수 없는 벽을 타고 오르지 않게 높이 맞추기를 건너뜀)는 아직 없습니다.
        const Engine::UWorld* World{Owner != nullptr ? Owner->GetWorld() : nullptr};
        const PhysicsRuntime::FPhysicsScene* Scene{World != nullptr ? World->GetPhysicsScene() : nullptr};
        PhysicsRuntime::FBodySweepHit LineHit{};

        if (Scene == nullptr || !Scene->SweepSphere(CapsuleLocation, FVector{0.0f, 0.0f, -(SweepDistance + PawnHalfHeight)}, Core::FLength::FromBase(0.0f), LineHit, IgnoreOwn) || LineHit.mDistance.GetBase() <= 0.0f) {
            return false;
        }

        const float LineDistance{std::max(-MaxPenetrationAdjust, LineHit.mDistance.GetBase() - PawnHalfHeight)};

        if (LineHit.mImpactNormal.z < KindaSmallNumber || LineHit.mImpactNormal.z < mWalkableFloorZ || LineDistance > SweepDistance) {
            return false;
        }

        OutFloorDistance = LineDistance;
        OutFloorNormal = LineHit.mImpactNormal;

        return true;
    }

    void UCharacterMovementComponent::PhysWalking(float DeltaTime, const FVector& InputDirection, bool HasRequest, const FVector& Request) {
        Engine::USceneComponent* Component{GetUpdatedComponent()};
        const FQuat Rotation{Component->GetTransform().mRotation};
        const FVector OldLocation{Component->GetTransform().mLocation};

        // 1. 입력·요청으로 수평 속도를 바꿉니다(가속, 제동 + 제동 마찰).
        CalcWalkingVelocity(DeltaTime, InputDirection, HasRequest, Request);
        const FVector Delta{GetVelocity() * DeltaTime};

        // 2~3. 수평 이동을 지금 바닥의 경사에 맞추고 sweep으로 옮깁니다(언리얼 MoveAlongFloor).
        if (!Delta.IsNearlyZero()) {
            Engine::FHitResult Hit{};
            SafeMoveUpdatedComponent(ComputeGroundMovementDelta(Delta, mCurrentFloorNormal), Rotation, true, Hit);
            float PercentTimeApplied{Hit.mTime};

            // 더 가파르지만 걸을 수 있는 면에 막히면, 남은 이동을 그 면의 경사로 다시 맞춰 이어 갑니다.
            if (Hit.mBlockingHit && IsWalkable(Hit) && Hit.mTime < 1.0f) {
                const float InitialPercentRemaining{1.0f - PercentTimeApplied};
                SafeMoveUpdatedComponent(ComputeGroundMovementDelta(Delta * InitialPercentRemaining, Hit.mImpactNormal), Rotation, true, Hit);
                PercentTimeApplied = std::clamp(PercentTimeApplied + Hit.mTime * InitialPercentRemaining, 0.0f, 1.0f);
            }

            // 그래도 막혀 있으면 먼저 턱을 넘어 보고, 못 넘으면(벽, 가파른 사면, 높은 턱) 남은 비율만큼 원래 이동을 면을 따라 미끄러뜨립니다.
            if (Hit.mBlockingHit && !StepUp(Delta * (1.0f - PercentTimeApplied), Hit)) {
                SlideAlongSurface(Delta, 1.0f - PercentTimeApplied, Hit.mNormal, Hit);
            }
        }

        // 4. 바닥을 찾아 2.15 cm 간격을 유지합니다. 못 찾으면 Falling입니다.
        float FloorDistance{};
        FVector FloorNormal{};

        if (!FindFloor(FloorDistance, FloorNormal)) {
            mCurrentFloorNormal = FVector{0.0f, 0.0f, 1.0f};
            SetMovementMode(Engine::EMovementMode::Falling);

            return;
        }

        mCurrentFloorNormal = FloorNormal;
        mCurrentFloorDistance = FloorDistance;

        // 언리얼 AdjustFloorHeight: 1.9 ~ 2.4 cm 범위를 벗어날 때만 평균 2.15 cm로 맞춥니다.
        if (FloorDistance < MinFloorDist || FloorDistance > MaxFloorDist) {
            Engine::FHitResult AdjustHit{};
            const float Average{(MinFloorDist + MaxFloorDist) * 0.5f};
            SafeMoveUpdatedComponent(FVector{0.0f, 0.0f, Average - FloorDistance}, Rotation, true, AdjustHit);
            mCurrentFloorDistance = AdjustHit.mBlockingHit ? FloorDistance + (Average - FloorDistance) * AdjustHit.mTime : Average;
        }

        // 5. 속도를 실제로 움직인 거리 ÷ dt로 바꾸고 수직 성분은 버립니다(언리얼 PhysWalking, MaintainHorizontalGroundVelocity).
        //    막혀서 못 간 만큼 속도도 줄어, 구석에서 W+D로 막혀 있다가 S를 누르면 첫 프레임부터 빠져나옵니다.
        if (DeltaTime > 0.0f) {
            FVector Velocity{(Component->GetTransform().mLocation - OldLocation) * (1.0f / DeltaTime)};
            Velocity.z = 0.0f;
            SetVelocity(Velocity);
        }
    }

    float UCharacterMovementComponent::SlideAlongSurface(const FVector& Delta, float Time, const FVector& Normal, Engine::FHitResult& Hit) {
        if (!Hit.mBlockingHit) {
            return 0.0f;
        }

        // 걷는 중에는 걸을 수 없는 위쪽 면을 수직 벽으로 봅니다. 노멀에 Z가 남으면 투영 결과에 +Z가 생겨 사면을 오르기 때문입니다.
        FVector SlideNormal{Normal};

        if (mMovementMode == Engine::EMovementMode::Walking && SlideNormal.z > 0.0f && !IsWalkable(Hit)) {
            const FVector Flat{SlideNormal.x, SlideNormal.y, 0.0f};
            SlideNormal = Flat.LengthSquared() > KindaSmallNumber ? Flat.Normalized() : FVector{};
        }

        // 원래 이동과 같은 쪽으로 미끄러질 때만 옮깁니다(언리얼 SlideAlongSurface의 (SlideDelta | Delta) > 0).
        const FVector Slide{ComputeSlideVector(Delta, Time, SlideNormal)};

        if (Slide.Dot(Delta) <= 0.0f) {
            return 0.0f;
        }

        // 두 번째로 막히면 그 자리에서 멈춥니다. 언리얼은 여기서 TwoWallAdjust로 한 번 더 미끄러집니다.
        SafeMoveUpdatedComponent(Slide, GetUpdatedComponent()->GetTransform().mRotation, true, Hit);

        return std::clamp(Hit.mTime, 0.0f, 1.0f);
    }

    bool UCharacterMovementComponent::StepUp(const FVector& Delta, const Engine::FHitResult& InHit) {
        const auto* Capsule{CoreUObject::Cast<Engine::UCapsuleComponent>(static_cast<const CoreUObject::UObject*>(GetUpdatedPrimitive()))};

        if (!InHit.mBlockingHit || mMovementMode != Engine::EMovementMode::Walking || mMaxStepHeight <= 0.0f || Capsule == nullptr) {
            return false;
        }

        Engine::USceneComponent* Component{GetUpdatedComponent()};
        const FQuat Rotation{Component->GetTransform().mRotation};
        const FVector OldLocation{Component->GetTransform().mLocation};
        const float PawnRadius{Capsule->GetScaledCapsuleRadius().GetBase()};
        const float PawnHalfHeight{Capsule->GetScaledCapsuleHalfHeight().GetBase()};

        // 1. 캡슐 윗부분(위쪽 반구 중심보다 높은 곳)이 닿았으면 턱이 아니라 천장·선반입니다.
        const float InitialImpactZ{InHit.mImpactPoint.z};

        if (InitialImpactZ > OldLocation.z + (PawnHalfHeight - PawnRadius)) {
            return false;
        }

        // 2. 바닥에서 떠 있는 간격만큼 올라갈 높이를 줄이고, 내려갈 때는 턱 높이 + 간격 최대값 두 배만큼 봅니다.
        //    예: 간격 2.15 cm → 위로 0.45 − 0.0215 = 0.4285 m, 아래로 0.45 + 0.048 = 0.498 m.
        const float FloorDist{std::max(0.0f, mCurrentFloorDistance)};
        const float PawnInitialFloorBaseZ{OldLocation.z - PawnHalfHeight - FloorDist};
        const float StepTravelUpHeight{std::max(mMaxStepHeight - FloorDist, 0.0f)};
        const float StepTravelDownHeight{mMaxStepHeight + MaxFloorDist * 2.0f};

        // 발밑보다 낮은 곳에 닿았으면 올라갈 턱이 아닙니다.
        if (InitialImpactZ <= PawnInitialFloorBaseZ) {
            return false;
        }

        // 실패하면 시작 위치로 되돌립니다(언리얼 FScopedCapsuleMovementUpdate의 RevertMove 대신 sweep 없이 옮김).
        const auto RevertMove{[this, Component, &OldLocation, &Rotation]() {
            MoveUpdatedComponent(OldLocation - Component->GetTransform().mLocation, Rotation, false, nullptr);

            return false;
        }};

        // 3. 위로: 수직 벽처럼 다룹니다.
        Engine::FHitResult SweepUpHit{};
        MoveUpdatedComponent(FVector{0.0f, 0.0f, StepTravelUpHeight}, Rotation, true, &SweepUpHit);

        if (SweepUpHit.mStartPenetrating) {
            return RevertMove();
        }

        // 4. 앞으로: 막히면 그 면을 따라 미끄러지고, 막힌 시각과 미끄러진 비율이 둘 다 0이면 넘을 수 없는 턱입니다.
        Engine::FHitResult Hit{};
        MoveUpdatedComponent(Delta, Rotation, true, &Hit);

        if (Hit.mBlockingHit) {
            if (Hit.mStartPenetrating) {
                return RevertMove();
            }

            const float ForwardHitTime{Hit.mTime};
            const float ForwardSlideAmount{SlideAlongSurface(Delta, 1.0f - Hit.mTime, Hit.mNormal, Hit)};

            if (ForwardHitTime == 0.0f && ForwardSlideAmount == 0.0f) {
                return RevertMove();
            }
        }

        // 5. 아래로: 턱 위(또는 원래 바닥)에 내려섭니다.
        MoveUpdatedComponent(FVector{0.0f, 0.0f, -StepTravelDownHeight}, Rotation, true, &Hit);

        if (Hit.mStartPenetrating) {
            return RevertMove();
        }

        if (Hit.mBlockingHit) {
            // 출발 바닥보다 턱 높이 넘게 높아졌으면 실패입니다. 예: 0.6 m 상자 위에 내려앉으면 0.6 > 0.45.
            const float DeltaZ{Hit.mImpactPoint.z - PawnInitialFloorBaseZ};

            if (DeltaZ > mMaxStepHeight) {
                return RevertMove();
            }

            // 걸을 수 없는 면: 이동을 마주 보거나(사면을 오르는 쪽) 출발보다 높아지면 실패입니다. 내려가는 쪽은 허용해 가장자리를 걸어 나갈 수 있습니다.
            if (!IsWalkable(Hit)) {
                if (Delta.Dot(Hit.mImpactNormal) < 0.0f || Hit.mLocation.z > OldLocation.z) {
                    return RevertMove();
                }
            }

            // FindFloor와 같은 기준으로, 캡슐 가장자리에 닿은 착지는 버립니다.
            if (!IsWithinEdgeTolerance(Hit.mLocation, Hit.mImpactPoint, PawnRadius)) {
                return RevertMove();
            }
        }

        return true;
    }

    bool UCharacterMovementComponent::DoJump() {
        if (mMovementMode != Engine::EMovementMode::Walking) {
            return false;
        }

        FVector Velocity{GetVelocity()};
        Velocity.z = std::max(Velocity.z, mJumpZVelocity);
        SetVelocity(Velocity);
        SetMovementMode(Engine::EMovementMode::Falling);

        return true;
    }

    float UCharacterMovementComponent::GetMaxWalkSpeed() const {
        return mMaxWalkSpeed;
    }

    bool UCharacterMovementComponent::SetMaxWalkSpeed(float Speed) {
        if (!std::isfinite(Speed) || Speed < 0.0f) {
            return false;
        }

        mMaxWalkSpeed = Speed;

        return true;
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

        // 수직 면은 절대 걷지 않습니다. 그다음 경사 문턱값과 비교합니다(언리얼 IsWalkable).
        return Hit.mImpactNormal.z >= KindaSmallNumber && Hit.mImpactNormal.z >= mWalkableFloorZ;
    }

    float Engine::UCharacterMovementComponent::GetMaxStepHeight() const {
        return mMaxStepHeight;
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

        // 3. 평균 속도로 이동량을 정합니다(언리얼 PhysFalling). 등가속도에서는 정확한 낙하 거리와 같습니다.
        const FVector Delta{(OldVelocity + Velocity) * (0.5f * DeltaTime)};

        // 4. sweep으로 옮깁니다. 막히면 Hit에 시각(mTime)과 면 노멀이 들어옵니다.
        Engine::FHitResult Hit{};
        SafeMoveUpdatedComponent(Delta, Rotation, true, Hit);

        if (!Hit.mBlockingHit) {
            SetVelocity(Velocity);

            return;
        }

        // 5-a. 걸을 수 있는 면이면 착지합니다. 그 면을 다음 Walking 틱의 바닥으로 씁니다.
        if (IsWalkable(Hit)) {
            Velocity.z = 0.0f;
            SetVelocity(Velocity);
            mCurrentFloorNormal = Hit.mImpactNormal;
            SetMovementMode(Engine::EMovementMode::Walking);

            return;
        }

        // 5-b. 벽이나 가파른 사면: Falling을 유지하고 남은 이동을 면을 따라 미끄러뜨립니다.
        const float Remaining{1.0f - std::clamp(Hit.mTime, 0.0f, 1.0f)};
        const float RemainingTime{Remaining * DeltaTime};
        const FVector Slide{ComputeSlideVector(Delta, Remaining, Hit.mNormal)};

        // 다음 프레임 속도는 계산한 미끄러짐 이동량 ÷ 남은 시간입니다(언리얼 PhysFalling).
        // 실제 이동량으로 정하면 sweep이 물러난 만큼(이동 길이의 10%, 0.1 ~ 1 cm) 속도가 매 프레임 깎여 사면에서 쌓이지 않습니다.
        // 남은 시간이 거의 없으면(프레임 끝에서 막힘) 속도를 면 위로 투영해 씁니다.
        FVector NewVelocity{};

        if (RemainingTime > KindaSmallNumber) {
            NewVelocity = Slide * (1.0f / RemainingTime);
        } else {
            NewVelocity = Velocity - Hit.mNormal * Velocity.Dot(Hit.mNormal);
        }

        // 원래 이동과 같은 쪽으로 미끄러질 때만 옮깁니다(언리얼 PhysFalling의 (Delta | Adjusted) > 0).
        if (!Slide.IsNearlyZero() && Slide.Dot(Delta) > 0.0f) {
            Engine::FHitResult SlideHit{};
            SafeMoveUpdatedComponent(Slide, Rotation, true, SlideHit);

            // 미끄러지다 걸을 수 있는 면에 닿으면 착지합니다.
            if (SlideHit.mBlockingHit && IsWalkable(SlideHit)) {
                NewVelocity.z = 0.0f;
                mCurrentFloorNormal = SlideHit.mImpactNormal;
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
