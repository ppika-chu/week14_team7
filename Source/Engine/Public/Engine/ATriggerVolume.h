/**
 * @file ATriggerVolume.h
 * @brief 폰이 상자 안으로 들어오면 지정한 씬을 여는 트리거 액터입니다. 언리얼 ATriggerVolume + OpenLevel 조합을 단순화했습니다.
 * @ingroup Engine
 * 규약
 * - 루트는 UBoxComponent이며 OverlapAll 프리셋과 겹침 이벤트를 켭니다. 들어오는 폰의 캡슐도 겹침 이벤트가 켜져 있어야 합니다.
 * - 겹침은 UWorld::UpdateOverlaps가 만들고, 씬 교체는 UWorld::OpenScene이 요청만 저장한 뒤 엔진이 콜백 밖에서 합니다.
 */

#pragma once

#include "Core/Types.h"
#include "Engine/AActor.h"
#include "ATriggerVolume.generated.h"

namespace Engine {
    class UPrimitiveComponent;

    /**
     * @brief 에디터와 씬 직렬화에서 생성할 수 있는 레벨 전환 트리거입니다.
     */
    UCLASS()
    class ATriggerVolume : public Engine::AActor {
        GENERATED_BODY()

    public:
        /**
         * @brief 빈 액터를 생성합니다.
         */
        ATriggerVolume() = default;

        /**
         * @brief 소유 컴포넌트를 해제합니다.
         */
        ~ATriggerVolume() override = default;

    public:
        /**
         * @brief 반 크기 (1, 1, 1) m 상자를 루트로 추가하고 OverlapAll과 겹침 이벤트를 켭니다.
         * @return 초기화했으면 true입니다.
         */
        bool InitializeDefaultComponents() override;

        /**
         * @brief 루트 상자의 겹침 시작 이벤트에 구독합니다.
         */
        void BeginPlay() override;

        /**
         * @brief 들어오면 열 씬 경로입니다. 프로젝트 Content 기준입니다. 예: "Maps/Dungeon.masset"
         */
        const Core::FString& GetTargetScene() const;

        /**
         * @brief 들어오면 열 씬 경로를 정합니다.
         * @param[in] Path 프로젝트 Content 기준 경로입니다. 비우면 아무 씬도 열지 않습니다.
         * @return 항상 true입니다.
         */
        bool SetTargetScene(const Core::FString& Path);

    private:
        /**
         * @brief 폰이 들어오면 mTargetScene을 엽니다(언리얼 OnActorBeginOverlap → UGameplayStatics::OpenLevel).
         */
        void OnBoxBeginOverlap(Engine::UPrimitiveComponent* Self, Engine::AActor* OtherActor, Engine::UPrimitiveComponent* OtherComponent);

    private:
        /**
         * @brief 들어오면 열 씬 경로입니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Trigger", Getter = GetTargetScene, Setter = SetTargetScene)
        Core::FString mTargetScene{};
    };
}
