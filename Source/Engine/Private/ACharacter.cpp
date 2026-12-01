/**
 * @file ACharacter.cpp
 * @brief 캐릭터 폰의 기본 컴포넌트와 점프를 구현합니다.
 * @ingroup Engine
 */

#include "Engine/ACharacter.h"
#include "Engine/Component/UCapsuleComponent.h"
#include "Engine/Component/UCharacterMovementComponent.h"
#include "Engine/Component/USkeletalMeshComponent.h"
#include "Core/Literals/UnitLiterals.h"
#include "CoreUObject/Reflection/Cast.h"
#include "CoreUObject/Reflection/NewObject.h"

#include <utility>

namespace Engine {

    namespace {

        template <typename T>
        T* FindFirstComponent(const Engine::AActor& Actor) {
            for (const auto& Component : Actor.GetComponents()) {
                if (auto* Found{CoreUObject::Cast<T>(Component.get())}) {
                    return Found;
                }
            }

            return nullptr;
        }

    }

    bool ACharacter::InitializeDefaultComponents() {
        using namespace Core::Literals;

        if (!GetComponents().empty()) {
            return false;
        }

        // 첫 씬 컴포넌트가 루트가 되므로 캡슐을 먼저 넣습니다.
        auto Capsule{CoreUObject::NewObject<Engine::UCapsuleComponent>()};
        Capsule->SetName("CapsuleComponent");
        Capsule->SetCapsuleRadius(0.34_m);
        Capsule->SetCapsuleHalfHeight(0.88_m);
        // 언리얼 캡슐처럼 겹침 이벤트를 켜 둡니다. 트리거 볼륨은 양쪽이 모두 켜져 있어야 반응합니다.
        Capsule->SetGenerateOverlapEvents(true);

        auto Mesh{CoreUObject::NewObject<Engine::USkeletalMeshComponent>()};
        Mesh->SetName("SkeletalMeshComponent");

        auto Movement{CoreUObject::NewObject<Engine::UCharacterMovementComponent>()};
        Movement->SetName("CharacterMovement");

        return AddComponent(std::move(Capsule)) && AddComponent(std::move(Mesh)) && AddComponent(std::move(Movement));
    }

    Engine::UCapsuleComponent* ACharacter::GetCapsuleComponent() const {
        return CoreUObject::Cast<Engine::UCapsuleComponent>(GetRootComponent());
    }

    Engine::USkeletalMeshComponent* ACharacter::GetMesh() const {
        return FindFirstComponent<Engine::USkeletalMeshComponent>(*this);
    }

    Engine::UCharacterMovementComponent* ACharacter::GetCharacterMovement() const {
        return FindFirstComponent<Engine::UCharacterMovementComponent>(*this);
    }

    bool ACharacter::Jump() {
        Engine::UCharacterMovementComponent* Movement{GetCharacterMovement()};

        return Movement != nullptr && Movement->DoJump();
    }

}
