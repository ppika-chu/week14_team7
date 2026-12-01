/**
 * @file ATriggerVolume.cpp
 * @brief 레벨 전환 트리거의 기본 컴포넌트와 겹침 처리를 구현합니다.
 * @ingroup Engine
 */

#include "Engine/ATriggerVolume.h"
#include "Engine/APawn.h"
#include "Engine/UWorld.h"
#include "Engine/Component/UBoxComponent.h"
#include "Core/Log/Log.h"
#include "CoreUObject/Reflection/Cast.h"
#include "CoreUObject/Reflection/NewObject.h"
#include "PhysicsRuntime/CollisionTypes.h"

#include <utility>

namespace Engine {

    namespace {
        DEFINE_LOG_CATEGORY_STATIC(LogTriggerVolume, Log, All);
    }

    bool ATriggerVolume::InitializeDefaultComponents() {
        if (!GetComponents().empty()) {
            return false;
        }

        auto Box{CoreUObject::NewObject<Engine::UBoxComponent>()};
        Box->SetName("TriggerBox");
        Box->SetBoxExtent(FVector{1.0f, 1.0f, 1.0f});
        Box->SetCollisionPreset(PhysicsRuntime::ECollisionPreset::OverlapAll);
        Box->SetGenerateOverlapEvents(true);

        return AddComponent(std::move(Box));
    }

    void ATriggerVolume::BeginPlay() {
        Engine::AActor::BeginPlay();

        if (auto* Box{CoreUObject::Cast<Engine::UPrimitiveComponent>(GetRootComponent())}) {
            Box->GetOnComponentBeginOverlap().AddDynamic(this, &ATriggerVolume::OnBoxBeginOverlap);
        }
    }

    const Core::FString& ATriggerVolume::GetTargetScene() const {
        return mTargetScene;
    }

    bool ATriggerVolume::SetTargetScene(const Core::FString& Path) {
        mTargetScene = Path;

        return true;
    }

    void ATriggerVolume::OnBoxBeginOverlap(Engine::UPrimitiveComponent*, Engine::AActor* OtherActor, Engine::UPrimitiveComponent*) {
        if (mTargetScene.empty() || CoreUObject::Cast<Engine::APawn>(OtherActor) == nullptr) {
            return;
        }

        Engine::UWorld* World{GetWorld()};

        // 교체는 요청만 저장하고 엔진이 이 콜백 밖에서 합니다. 실패 이유는 경로가 없거나 게임·PIE 월드가 아닌 경우입니다.
        if (World == nullptr || !World->OpenScene(mTargetScene)) {
            MACAW_LOG(LogTriggerVolume, Warning, "Trigger volume '{}' could not open scene '{}'.", GetName(), mTargetScene);
        }
    }

}
