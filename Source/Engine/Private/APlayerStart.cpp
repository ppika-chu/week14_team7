/**
 * @file APlayerStart.cpp
 * @brief 시작 지점 액터의 기본 컴포넌트를 구성합니다.
 * @ingroup Engine
 */

#include "Engine/APlayerStart.h"
#include "Engine/Component/UBillboardComponent.h"
#include "CoreUObject/Reflection/NewObject.h"

#include <utility>

namespace Engine {

    bool APlayerStart::InitializeDefaultComponents() {
        if (!GetComponents().empty()) {
            return false;
        }

        auto Sprite{CoreUObject::NewObject<Engine::UBillboardComponent>()};
        Sprite->SetName("Sprite");

        return AddComponent(std::move(Sprite));
    }

}
