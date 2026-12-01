/**
 * @file UStubNavMovementComponent.h
 * @brief 캐릭터 이동(C2)이 나오기 전까지 쓰는, 지형에 붙어 미끄러지는 이동 스텁입니다.
 * @ingroup Engine
 * 규약
 * - 플레이어 입력(ConsumeInputVector)과 경로 추종 요청(RequestDirectMove)을 한 속도로 합칩니다.
 * - 충돌은 하지 않습니다. C2에서 UCharacterMovementComponent로 바꿔 끼웁니다.
 */

#pragma once

#include "Core/ReflectionMacros.h"
#include "CoreUObject/TObjectRef.h"
#include "Engine/Component/UPawnMovementComponent.h"
#include "UStubNavMovementComponent.generated.h"

namespace Engine {

    class ALandscape;

    /**
     * @brief 입력과 경로 요청을 합친 속도로 XY를 옮기고, 지형이 있으면 Z를 지형 높이 + 캡슐 반키로 맞춥니다.
     * @details 속도 합치기는 언리얼 UCharacterMovementComponent::CalcVelocity와 같은 순서입니다.
     *          1) 입력 방향을 길이 1로 제한(CharacterMovementComponent.cpp:8136 GetClampedToMaxSize(1)) × mMaxSpeed
     *          2) 요청 속력을 mMaxSpeed로 제한(CharacterMovementComponent.cpp:3978 Min(MaxSpeed, RequestedSpeed))
     *          3) 두 속도를 더한 뒤 합도 mMaxSpeed로 제한
     *          지형 처리:
     *          - 월드에 ALandscape가 없으면(던전) XY만 옮기고 Z는 그대로 둡니다.
     *          - 지형이 있고 새 XY가 지형 안이면 Z = 지형 높이 + 캡슐 반키입니다.
     *          - 지형이 있는데 새 XY가 지형 밖이면 이번 프레임은 움직이지 않습니다(가장자리에서 멈춤).
     * @ingroup Engine
     */
    UCLASS()
    class UStubNavMovementComponent : public Engine::UPawnMovementComponent {
        GENERATED_BODY()

    public:
        /**
         * @brief 입력과 요청을 합쳐 한 프레임 이동합니다.
         * @param[in] DeltaTime 초 단위 시간 간격입니다.
         */
        void Tick(float DeltaTime) override;

        /**
         * @brief 최고 속력(m/s)입니다.
         */
        float GetMaxSpeed() const;

        /**
         * @brief 최고 속력(m/s)을 정합니다.
         * @param[in] MaxSpeed 0 이상의 유한값입니다.
         * @return 값이 올바르면 true입니다.
         */
        bool SetMaxSpeed(float MaxSpeed);

    private:
        /**
         * @brief 월드의 지형을 찾습니다. 한 번 찾은 지형은 기억하고, 사라졌으면 다시 찾습니다.
         * @return 지형의 비소유 주소이며, 월드에 지형이 없으면 nullptr입니다.
         */
        Engine::ALandscape* FindLandscape();

    private:
        /**
         * @brief 최고 속력(m/s)입니다. 입력 속도, 요청 속도, 합친 속도 모두 이 값으로 제한합니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Movement", Getter = GetMaxSpeed, Setter = SetMaxSpeed)
        float mMaxSpeed{3.0f};

        /**
         * @brief 마지막으로 찾은 지형입니다.
         */
        CoreUObject::TObjectRef<Engine::ALandscape> mLandscape{};
    };

}
