/**
 * @file UCharacterMovementComponent.h
 * @brief 캡슐 sweep으로 걷고 떨어지는 캐릭터 이동입니다. 언리얼 UCharacterMovementComponent를 단순화했습니다.
 * @ingroup Engine
 * 규약
 * - 모드는 Walking과 Falling 두 개입니다. 걸을 수 있는 바닥이면 Walking, 아니면 Falling입니다.
 * - 걸을 수 있는 바닥: 부딪힌 면의 노멀 Z ≥ mWalkableFloorZ = cos(mWalkableFloorAngle)(언리얼 IsWalkable, CharacterMovementComponent.cpp:6983).
 * - 설정값은 언리얼 기본값을 m 단위로 옮겼습니다(600 cm/s → 6 m/s, 2048 cm/s² → 20.48 m/s²).
 * - C2-1에서는 Falling만 동작합니다. Walking은 C2-2에서 채웁니다(지금은 제자리에 멈춥니다).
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
         * @brief 걸을 수 있는 최대 경사(도)를 정하고 mWalkableFloorZ = cos(각도)를 함께 계산합니다(언리얼 :7026).
         * @param[in] Angle 0 ~ 90도입니다. 범위를 벗어나면 잘라 냅니다.
         * @return 값이 유한하면 true입니다.
         */
        bool SetWalkableFloorAngle(float Angle);

        /**
         * @brief 부딪힌 면이 걸을 수 있는 바닥인지 판정합니다(언리얼 IsWalkable :6983).
         * @param[in] Hit sweep 결과입니다.
         * @return 막혔고, 시작부터 겹치지 않았고, 면 노멀 Z가 mWalkableFloorZ 이상이면 true입니다.
         */
        bool IsWalkable(const Engine::FHitResult& Hit) const;

    private:
        /**
         * @brief Falling 한 프레임: 공중 입력과 중력으로 속도를 바꾸고 평균 속도로 sweep 이동합니다(언리얼 PhysFalling :4887).
         * @param[in] DeltaTime 초 단위 시간 간격입니다.
         * @param[in] InputDirection 길이 1 이하로 제한한 수평 입력 방향입니다.
         */
        void PhysFalling(float DeltaTime, const FVector& InputDirection);

        /**
         * @brief 막힌 뒤 남은 이동을 면 위로 투영합니다. Falling이면 위로 꺾인 성분을 HandleSlopeBoosting으로 줄입니다(언리얼 :3735).
         * @param[in] Delta 이번 프레임에 계획한 전체 이동입니다.
         * @param[in] Time 남은 비율 0 ~ 1입니다(1 − mTime).
         * @param[in] Normal 막은 면의 노멀입니다.
         * @return 남은 시간 동안 면을 따라 옮길 이동입니다.
         */
        FVector ComputeSlideVector(const FVector& Delta, float Time, const FVector& Normal) const;

        /**
         * @brief 미끄러진 이동이 원래 가려던 높이보다 위로 가면 그만큼 줄입니다(언리얼 HandleSlopeBoosting :3749).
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
         * @brief 공중에서 받는 입력 비율입니다. 언리얼 기본값 0.05(:729)입니다.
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
    };

}
