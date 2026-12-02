/**
 * @file UNavigationSystemBase.h
 * @brief 월드마다 하나씩 두는 내비 시스템의 추상 기반입니다.
 * @ingroup Engine
 * 규약 (Day 3부터는 4명 합의 없이 수정하지 않습니다)
 * - 언리얼 NavigationSystemBase.h를 따르되, 디테일 패널에 보일 필요가 없어 리플렉션 없는 C++ 추상 클래스로 둡니다.
 * - 수명 주기: 시스템은 월드마다 새로 만듭니다(에디터 월드는 EditorMode, 플레이 월드는 PIEMode).
 *   빌드된 내비메시 데이터는 레벨에 들어 있다가 월드를 복제할 때 함께 복사됩니다. 시스템 객체를 다른 월드로 옮기지 않습니다.
 * - UWorld에 담을 자리와 실제 생성은 S5(가짜 구현)에서 추가합니다.
 */

#pragma once

#include "Engine/AI/Navigation/FNavAgentProperties.h"
#include "Engine/AI/Navigation/NavigationTypes.h"

#include <optional>

namespace Engine {

    class UWorld;

    /**
     * @brief 월드마다 하나씩 두는 내비 시스템의 추상 기반입니다. 가짜 구현(S5)과 실제 구현(D 트랙)이 상속합니다.
     * @ingroup Engine
     */
    class UNavigationSystemBase {
    public:
        /**
         * @brief 파생 구현이 소유한 리소스를 정리합니다.
         */
        virtual ~UNavigationSystemBase() = default;

        /**
         * @brief 월드에 붙어 동작을 시작합니다.
         * @param[in] World 이 시스템을 소유하는 월드입니다.
         * @param[in] Mode 월드의 종류입니다.
         */
        virtual void InitializeForWorld(Engine::UWorld& World, Engine::ENavigationSystemRunMode Mode) = 0;

        /**
         * @brief 월드가 사라지기 전에 리소스를 정리합니다.
         */
        virtual void CleanUp() = 0;

        /**
         * @brief 그 자리에서 길을 찾아 결과를 반환합니다.
         * @param[in] Agent 길을 찾는 에이전트의 몸 정보입니다.
         * @param[in] Query 출발점과 목표점입니다.
         * @return 결과 상태와 경로입니다. 구현은 내준 경로를 FNavPathWeakPtr로 기억해야 합니다.
         */
        virtual Engine::FPathFindingResult FindPathSync(const Engine::FNavAgentProperties& Agent, const Engine::FPathFindingQuery& Query) = 0;

        /**
         * @brief 빌드한 내비메시를 월드의 디버그 버퍼에 그립니다. 뷰포트가 내비 표시를 켰을 때만 부릅니다.
         * @param[in,out] World 디버그 도형을 쌓을 월드이며, 이 시스템을 소유한 월드와 같습니다.
         * @note 기본 구현은 아무것도 그리지 않습니다. 표시가 필요한 구현만 재정의합니다.
         */
        virtual void DrawDebugNavigation(Engine::UWorld& World) {
            (void)World;
        }

        virtual void UpdateNavigationGuidance(Engine::UWorld& World) {
            (void)World;
        }

        /**
         * @brief 경로 안내 목적지 설정
         * @param[in] Goal: 목적지, nullopt이면 안내 끔
         */
        virtual void SetGuidanceGoal(const std::optional<FVector>& Goal) {
            (void)Goal;
        }

        virtual void BuildNavigation() {}
    };

}
