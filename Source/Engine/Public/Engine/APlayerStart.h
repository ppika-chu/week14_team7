/**
 * @file APlayerStart.h
 * @brief 씬이 시작될 때 플레이어 캐릭터를 놓을 위치입니다. 언리얼 APlayerStart를 단순화했습니다.
 * @ingroup Engine
 * 규약
 * - 위치는 캐릭터 캡슐 중심 높이입니다. 예: 바닥 z = 0, 반키 0.9 m 캐릭터면 z ≈ 0.92에 둡니다.
 * - 게임 모드가 없으므로 UWorld::BeginPlay가 액터 BeginPlay 전에 첫 ACharacter를 첫 APlayerStart로 옮깁니다(언리얼 RestartPlayer 역할).
 */

#pragma once

#include "Engine/AActor.h"
#include "APlayerStart.generated.h"

namespace Engine {

    /**
     * @brief 에디터와 씬 직렬화에서 생성할 수 있는 시작 지점입니다.
     */
    UCLASS()
    class APlayerStart : public Engine::AActor {
        GENERATED_BODY()

    public:
        /**
         * @brief 빈 액터를 생성합니다.
         */
        APlayerStart() = default;

        /**
         * @brief 소유 컴포넌트를 해제합니다.
         */
        ~APlayerStart() override = default;

    public:
        /**
         * @brief 에디터에서 보이도록 빌보드를 루트로 추가합니다.
         * @return 초기화했으면 true입니다.
         */
        bool InitializeDefaultComponents() override;
    };
}
