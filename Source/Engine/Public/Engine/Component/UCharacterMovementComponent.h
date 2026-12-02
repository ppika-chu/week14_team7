/**
 * @file UCharacterMovementComponent.h
 * @brief 캡슐 sweep으로 걷고 떨어지는 캐릭터 이동입니다. 언리얼 UCharacterMovementComponent를 단순화했습니다.
 * @ingroup Engine
 * 규약
 * - 모드는 Walking과 Falling 두 개입니다. 걸을 수 있는 바닥이면 Walking, 아니면 Falling입니다.
 * - 걸을 수 있는 바닥: 부딪힌 면의 노멀 Z ≥ mWalkableFloorZ = cos(mWalkableFloorAngle)(언리얼 IsWalkable).
 * - 설정값은 언리얼 기본값을 m 단위로 옮겼습니다(600 cm/s → 6 m/s, 2048 cm/s² → 20.48 m/s²).
 * - Walking: 수평 이동량은 유지하고 Z만 바닥 경사에 맞추며(언리얼 bMaintainHorizontalGroundVelocity), 매 틱 바닥을 찾아 1.9 ~ 2.4 cm 간격을 유지합니다.
 *   바닥을 못 찾으면 Falling으로 바꿉니다. 걸을 수 없는 면에 막히면 먼저 턱 넘기(언리얼 StepUp)를 시도하고, 실패하면 면을 따라 미끄러집니다(언리얼 SlideAlongSurface).
 *   프레임 끝 속도는 실제로 움직인 거리 ÷ dt의 수평 성분입니다(언리얼 PhysWalking, MaintainHorizontalGroundVelocity).
 */

#pragma once

#include "Core/ReflectionMacros.h"
#include "Core/Math/FVector.h"
#include "Engine/Component/UPawnMovementComponent.h"
#include "UCharacterMovementComponent.generated.h"

namespace Engine {

    struct FHitResult;

    /**
     * @brief 캐릭터 이동 모드입니다. 언리얼 EMovementMode의 MOVE_Walking, MOVE_Falling에 해당합니다.
     */
    enum class EMovementMode : Uint8 {
        Walking,
        Falling
    };

    /**
     * @brief 캡슐을 sweep으로 옮기며 중력, 착지, 미끄러짐을 처리하는 캐릭터 이동 컴포넌트입니다.
     * @ingroup Engine
     */
    UCLASS()
    class UCharacterMovementComponent : public Engine::UPawnMovementComponent {
        GENERATED_BODY()

    public:
        /**
         * @brief 현재 모드의 이동을 한 프레임 진행합니다.
         * @param[in] DeltaTime 초 단위 시간 간격입니다.
         */
        void Tick(float DeltaTime) override;

        /**
         * @brief 현재 이동 모드입니다.
         */
        Engine::EMovementMode GetMovementMode() const;

        /**
         * @brief 이동 모드를 바꿉니다. 언리얼 SetMovementMode와 같습니다.
         * @param[in] Mode 새 모드입니다.
         */
        void SetMovementMode(Engine::EMovementMode Mode);

        /**
         * @brief 걸을 수 있는 최대 경사(도)입니다.
         */
        float GetWalkableFloorAngle() const;

        /**
         * @brief 걸을 수 있는 최대 경사(도)를 정하고 mWalkableFloorZ = cos(각도)를 함께 계산합니다(언리얼 SetWalkableFloorAngle).
         * @param[in] Angle 0 ~ 90도입니다. 범위를 벗어나면 잘라 냅니다.
         * @return 값이 유한하면 true입니다.
         */
        bool SetWalkableFloorAngle(float Angle);

        /**
         * @brief 걷는 중이면 Z 속도를 max(지금 Z, mJumpZVelocity)로 올리고 Falling으로 바꿉니다(언리얼 DoJump).
         * @return 점프했으면 true입니다. 이미 공중이면 false입니다.
         */
        bool DoJump();

        /**
         * @brief 걷기 최고 속력(m/s)입니다.
         */
        float GetMaxWalkSpeed() const;

        /**
         * @brief 걷기 최고 속력(m/s)을 바꿉니다. 달리기·걷기·웅크리기 전환에 씁니다. 예: 걷기 1.5, 보통 3.5, 달리기 6.
         * @param[in] Speed 0 이상의 유한한 값입니다.
         * @return 값이 유효하면 true입니다.
         */
        bool SetMaxWalkSpeed(float Speed);

        /**
         * @brief 부딪힌 면이 걸을 수 있는 바닥인지 판정합니다(언리얼 IsWalkable).
         * @param[in] Hit sweep 결과입니다.
         * @return 막혔고, 시작부터 겹치지 않았고, 면 노멀 Z가 mWalkableFloorZ 이상이면 true입니다.
         */
        bool IsWalkable(const Engine::FHitResult& Hit) const;

        /**
         * @brief 걸어서 올라가거나 붙어 내려갈 수 있는 턱 높이(m)를 반환합니다.
         */
        float GetMaxStepHeight() const;

    private:
        /**
         * @brief Walking 한 프레임: 속도 계산 → 경사에 맞춘 sweep 이동과 미끄러짐 → 바닥 찾기와 간격 유지 또는 Falling 전환 → 실제 이동으로 속도 갱신(언리얼 PhysWalking, MoveAlongFloor).
         * @param[in] DeltaTime 초 단위 시간 간격입니다.
         * @param[in] InputDirection 길이 1 이하로 제한한 수평 입력 방향입니다.
         * @param[in] HasRequest 이번 틱에 경로 요청이 있는지입니다.
         * @param[in] Request 경로 요청 속도(m/s)입니다.
         */
        void PhysWalking(float DeltaTime, const FVector& InputDirection, bool HasRequest, const FVector& Request);

        /**
         * @brief 걷기 속도를 바꿉니다. 입력은 최대 가속도로 가속, 요청은 요청 속도로 다가감, 둘 다 없으면 제동 감속 + 제동 마찰로 멈춥니다(언리얼 CalcVelocity).
         */
        void CalcWalkingVelocity(float DeltaTime, const FVector& InputDirection, bool HasRequest, const FVector& Request);

        /**
         * @brief 수평 이동량은 그대로 두고 Z만 바닥 경사에 맞춥니다(언리얼 ComputeGroundMovementDelta).
         * @param[in] Delta 수평 이동량입니다.
         * @param[in] FloorNormal 바닥 노멀입니다. 평지거나 걸을 수 없는 면이면 Delta를 그대로 돌려줍니다.
         */
        FVector ComputeGroundMovementDelta(const FVector& Delta, const FVector& FloorNormal) const;

        /**
         * @brief 캡슐을 아래로 max(2.4 cm, 계단 높이 + 2.4 cm)만큼 쓸어 걸을 수 있는 바닥을 찾습니다(언리얼 FindFloor, ComputeFloorDist).
         * @details 1) 키를 (반키 − 반경)의 10%만큼 줄인 캡슐을 그만큼 더 길게 쓸고, 결과 거리에서 줄인 만큼 뺍니다.
         *          2) 충돌점이 가장자리 허용 범위 밖이거나 시작부터 겹쳤으면, 반경을 0.15 cm 줄이고 키를 (반키 − 반경)의 90%만큼 줄인 캡슐로 다시 씁니다.
         *          3) 면 법선(ImpactNormal)이 걸을 수 있고 거리가 쓸어 본 거리 이내면 바닥입니다.
         *          4) sweep이 걸을 수 없는 면에 먼저 닿았으면 캡슐 중심에서 아래로 선을 쏴, 중심 바로 밑이 걸을 수 있는 바닥인지 다시 봅니다.
         *             예: 60° 사면 밑에 서면 캡슐은 사면에 먼저 닿지만 중심 밑 평지는 2.15 cm 아래에 있습니다.
         * @param[out] OutFloorDistance 캡슐 바닥에서 바닥면까지의 거리(m)입니다. 겹침을 빠져나와야 하면 음수일 수 있습니다.
         * @param[out] OutFloorNormal 바닥 면 법선입니다.
         * @return 걸을 수 있는 바닥을 찾았으면 true입니다.
         */
        bool FindFloor(float& OutFloorDistance, FVector& OutFloorNormal) const;

        /**
         * @brief 충돌점이 캡슐 중심에서 수평으로 (반경 − 0.15 cm)보다 가까운지 판정합니다(언리얼 IsWithinEdgeTolerance).
         * @details 바닥 sweep이 옆에 붙은 물체나 모서리 끝을 캡슐 옆면으로 스친 경우를 걸러 냅니다.
         * @param[in] CapsuleLocation 캡슐 중심의 월드 위치입니다.
         * @param[in] TestImpactPoint 충돌점의 월드 위치입니다.
         * @param[in] CapsuleRadius 쓸어 본 캡슐 반경(m)입니다.
         * @return 수평 거리가 max(0.15 cm, 반경 − 0.15 cm)보다 작으면 true입니다.
         */
        bool IsWithinEdgeTolerance(const FVector& CapsuleLocation, const FVector& TestImpactPoint, float CapsuleRadius) const;

        /**
         * @brief Falling 한 프레임: 공중 입력과 중력으로 속도를 바꾸고 평균 속도로 sweep 이동합니다(언리얼 PhysFalling).
         * @param[in] DeltaTime 초 단위 시간 간격입니다.
         * @param[in] InputDirection 길이 1 이하로 제한한 수평 입력 방향입니다.
         */
        void PhysFalling(float DeltaTime, const FVector& InputDirection);

        /**
         * @brief 막힌 뒤 남은 이동을 면 위로 투영합니다. Falling이면 위로 꺾인 성분을 HandleSlopeBoosting으로 줄입니다(언리얼 ComputeSlideVector).
         * @param[in] Delta 이번 프레임에 계획한 전체 이동입니다.
         * @param[in] Time 남은 비율 0 ~ 1입니다(1 − mTime).
         * @param[in] Normal 막은 면의 노멀입니다.
         * @return 남은 시간 동안 면을 따라 옮길 이동입니다.
         */
        FVector ComputeSlideVector(const FVector& Delta, float Time, const FVector& Normal) const;

        /**
         * @brief 막은 면을 따라 남은 이동을 sweep으로 옮깁니다(언리얼 UMovementComponent::SlideAlongSurface, UCharacterMovementComponent::SlideAlongSurface).
         * @details Walking 중 걸을 수 없는 위쪽 면이면 노멀의 Z를 0으로 눕혀 수직 벽처럼 다룹니다. 예: 60° 사면 노멀 (−0.866, 0, 0.5) → (−1, 0, 0).
         *          눕히지 않으면 정면 Δ (0.1, 0, 0)이 (0.025, 0, 0.0433)으로 투영되어 사면을 오릅니다.
         *          미끄러지다 두 번째로 막히면 그 자리에서 멈춥니다. 언리얼의 TwoWallAdjust는 아직 없습니다.
         * @param[in] Delta 이번 프레임에 계획한 전체 이동입니다.
         * @param[in] Time 남은 비율 0 ~ 1입니다.
         * @param[in] Normal 막은 면의 접촉 노멀(mNormal)입니다.
         * @param[in,out] Hit 막은 충돌입니다. 미끄러짐 sweep의 결과로 바뀝니다.
         * @return 미끄러짐 sweep이 쓴 비율 0 ~ 1입니다. 미끄러지지 않았으면 0입니다.
         */
        float SlideAlongSurface(const FVector& Delta, float Time, const FVector& Normal, Engine::FHitResult& Hit);

        /**
         * @brief 막힌 턱을 올라→앞으로→내려 넘어갑니다. 조건이 안 맞으면 시작 위치로 되돌리고 false입니다(언리얼 StepUp).
         * @details 1) 충돌점이 캡슐 위쪽 반구 중심보다 높거나 발밑(바닥면)보다 낮으면 시도하지 않습니다.
         *          2) 위로 (턱 높이 − 바닥 간격)만큼, 앞으로 Delta만큼, 아래로 (턱 높이 + 2 × 2.4 cm)만큼 sweep합니다.
         *             앞에서 막히면 미끄러지고, 막힌 시각과 미끄러진 비율이 둘 다 0이면 실패입니다.
         *          3) 내려와 닿은 곳이 출발 바닥보다 턱 높이 넘게 높거나, 걸을 수 없는 면이 이동을 마주 보거나 출발보다 높거나,
         *             충돌점이 캡슐 가장자리 밖이면 실패입니다.
         *          예: 0.3 m 턱 → 0.4285 m 올라 0.1 m 나아간 뒤 0.498 m 내려 턱 위(높이 차 0.3 ≤ 0.45)에 섭니다. 0.6 m 턱은 앞이 막혀 실패합니다.
         *          언리얼의 바닥 결과 재사용(FStepDownResult), CanCharacterStepUp 같은 컴포넌트 설정은 없습니다.
         * @param[in] Delta 남은 이동(원래 Δ × 남은 비율)입니다.
         * @param[in] Hit 막은 충돌입니다.
         * @return 턱을 넘었으면 true입니다.
         */
        bool StepUp(const FVector& Delta, const Engine::FHitResult& Hit);

        /**
         * @brief 미끄러진 이동이 원래 가려던 높이보다 위로 가면 그만큼 줄입니다(언리얼 HandleSlopeBoosting).
         * @details 원래 아래로 가던 이동이면 위로 꺾인 성분을 0으로 하고, 줄인 나머지는 면과 평행한 수평 이동으로 바꿉니다.
         * @param[in] SlideResult 투영한 이동입니다.
         * @param[in] Delta 원래 계획한 전체 이동입니다.
         * @param[in] Time 남은 비율 0 ~ 1입니다.
         * @param[in] Normal 막은 면의 노멀입니다.
         * @return 위로 꺾인 성분을 줄인 이동입니다.
         */
        FVector HandleSlopeBoosting(const FVector& SlideResult, const FVector& Delta, float Time, const FVector& Normal) const;

        /**
         * @brief 월드 물리 설정의 중력(m/s²)입니다. 런타임이 없으면 (0, 0, −9.81)입니다.
         */
        FVector GetGravity() const;

    private:
        /**
         * @brief 현재 이동 모드입니다. 바닥 없이 시작하므로 Falling입니다.
         */
        Engine::EMovementMode mMovementMode{Engine::EMovementMode::Falling};

        /**
         * @brief 걷기 최고 속력(m/s)입니다. 공중에서도 수평 속력은 이 값을 넘지 않습니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Movement")
        float mMaxWalkSpeed{6.0f};

        /**
         * @brief 입력으로 낼 수 있는 최대 가속도(m/s²)입니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Movement")
        float mMaxAcceleration{20.48f};

        /**
         * @brief 공중에서 받는 입력 비율입니다. 언리얼 기본값 0.05입니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Movement")
        float mAirControl{0.05f};

        /**
         * @brief 떨어지는 속력의 상한(m/s)입니다. 언리얼 PhysicsVolume 기본값 4000 cm/s입니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Movement")
        float mTerminalVelocity{40.0f};

        /**
         * @brief 걸을 수 있는 최대 경사(도)입니다. 언리얼 기본값 44.765°입니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Movement", Getter = GetWalkableFloorAngle, Setter = SetWalkableFloorAngle)
        float mWalkableFloorAngle{44.765f};

        /**
         * @brief cos(mWalkableFloorAngle)입니다. 노멀 Z가 이 값 이상이면 걸을 수 있습니다.
         */
        float mWalkableFloorZ{0.71f};

        /**
         * @brief 지면 마찰입니다. 제동할 때 제동 마찰 배율을 곱해 씁니다. 언리얼 기본값 8입니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Movement")
        float mGroundFriction{8.0f};

        /**
         * @brief 제동할 때 지면 마찰에 곱하는 배율입니다. 언리얼 기본값 2입니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Movement")
        float mBrakingFrictionFactor{2.0f};

        /**
         * @brief 입력이 없을 때의 고정 제동 감속(m/s²)입니다. 언리얼은 최대 가속도와 같은 값입니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Movement")
        float mBrakingDecelerationWalking{20.48f};

        /**
         * @brief 걸어서 올라가거나 붙어 내려갈 수 있는 턱 높이(m)입니다. 언리얼 기본값 45 cm입니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Movement")
        float mMaxStepHeight{0.45f};

        /**
         * @brief 점프를 시작할 때의 위쪽 속도(m/s)입니다. 언리얼 기본값 420 cm/s입니다.
         * @details 중력 9.81 m/s²이면 최고 높이는 4.2² / (2 × 9.81) ≈ 0.90 m이고, 다시 땅에 닿기까지 2 × 4.2 / 9.81 ≈ 0.86 s입니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Movement")
        float mJumpZVelocity{4.2f};

        /**
         * @brief 지금 밟고 있는 바닥의 노멀입니다. 다음 Walking 틱의 경사 이동에 씁니다.
         */
        FVector mCurrentFloorNormal{0.0f, 0.0f, 1.0f};

        /**
         * @brief 지금 밟고 있는 바닥까지 캡슐 바닥의 거리(m)입니다. StepUp이 올라갈 높이에서 뺍니다(언리얼 CurrentFloor.FloorDist).
         */
        float mCurrentFloorDistance{};

        /**
         * @brief 바닥과 유지할 최소 간격(m)입니다(언리얼 MIN_FLOOR_DIST 1.9 cm).
         */
        static constexpr float MinFloorDist{0.019f};

        /**
         * @brief 바닥과 유지할 최대 간격(m)입니다(언리얼 MAX_FLOOR_DIST 2.4 cm).
         */
        static constexpr float MaxFloorDist{0.024f};

        /**
         * @brief 바닥 sweep에서 캡슐 가장자리로 스친 충돌을 버리는 폭(m)입니다(언리얼 SWEEP_EDGE_REJECT_DISTANCE 0.15 cm).
         */
        static constexpr float SweepEdgeRejectDistance{0.0015f};
    };

}
