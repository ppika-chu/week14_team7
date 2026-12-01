/**
 * @file ACharacter.h
 * @brief 캡슐 루트, 스켈레탈 메시, 캐릭터 이동 컴포넌트를 갖춘 걷는 폰입니다. 언리얼 ACharacter를 단순화했습니다.
 * @ingroup Engine
 * 규약
 * - 루트는 캡슐이며 액터 위치는 캡슐 중심입니다. 이동은 UCharacterMovementComponent가 캡슐을 sweep해 처리합니다.
 * - 입력은 APawn::AddMovementInput으로 넣고, 점프는 Jump로 요청합니다.
 */

#pragma once

#include "Engine/APawn.h"
#include "ACharacter.generated.h"

namespace Engine {
    class UCapsuleComponent;
    class UCharacterMovementComponent;
    class USkeletalMeshComponent;

    /**
     * @brief 에디터와 씬 직렬화에서 생성할 수 있는 캐릭터 폰입니다.
     */
    UCLASS()
    class ACharacter : public Engine::APawn {
        GENERATED_BODY()

    public:
        /**
         * @brief 빈 액터를 생성합니다.
         */
        ACharacter() = default;

        /**
         * @brief 소유 컴포넌트를 해제합니다.
         */
        ~ACharacter() override = default;

    public:
        /**
         * @brief 캡슐(반경 0.34 m, 반키 0.88 m, 언리얼 기본값) → 스켈레탈 메시 → 캐릭터 이동 순서로 기본 컴포넌트를 추가합니다.
         * @return 초기화했으면 true입니다.
         */
        bool InitializeDefaultComponents() override;

        /**
         * @brief 루트 캡슐을 반환합니다.
         */
        Engine::UCapsuleComponent* GetCapsuleComponent() const;

        /**
         * @brief 첫 스켈레탈 메시 컴포넌트를 반환합니다.
         */
        Engine::USkeletalMeshComponent* GetMesh() const;

        /**
         * @brief 첫 캐릭터 이동 컴포넌트를 반환합니다.
         */
        Engine::UCharacterMovementComponent* GetCharacterMovement() const;

        /**
         * @brief 걷는 중이면 위로 점프 속도를 주고 Falling으로 바꿉니다(언리얼 ACharacter::Jump → CharacterMovement::DoJump).
         * @return 점프했으면 true입니다.
         */
        bool Jump();
    };
}
