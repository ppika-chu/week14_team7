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

#include "Core/Types.h"
#include "Engine/AI/Navigation/FNavAgentProperties.h"
#include "Engine/AI/Navigation/NavigationTypes.h"

#include <filesystem>
#include <optional>

namespace Engine {

    class UWorld;

    /**
     * @brief 장면 파일 옆에 두는 내비메시 에셋의 경로를 만듭니다.
     * @details 언리얼이 내비메시를 레벨과 함께 저장하는 것을 흉내 내어 "<장면 이름>_NavMesh.masset"으로 둡니다.
     *          에디터와 런타임이 같은 규칙을 써야 하므로 이 한 곳에서만 만듭니다.
     * @param[in] ScenePath 장면 파일(.masset)의 경로입니다.
     * @return 내비메시 에셋의 경로이며, 장면 경로가 비어 있으면 빈 경로입니다.
     */
    inline std::filesystem::path MakeNavMeshAssetPath(const std::filesystem::path& ScenePath) {
        if (ScenePath.empty()) {
            return {};
        }

        return ScenePath.parent_path() / (ScenePath.stem().wstring() + L"_NavMesh.masset");
    }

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

        /**
         * @brief 구워 둔 내비메시를 내비메시 에셋 파일로 저장합니다.
         * @param[in] Path 저장할 .masset 파일의 경로입니다.
         * @param[out] Error 실패 원인을 받을 오류 문자열입니다.
         * @return 요청한 처리를 완료하면 true, 실패하면 false입니다.
         */
        virtual bool SaveNavMesh(const std::filesystem::path& Path, Core::FString& Error) {
            (void)Path;
            Error = "This navigation system cannot save a nav mesh asset";

            return false;
        }

        /**
         * @brief 내비메시 에셋 파일을 읽어 다시 굽지 않고 내비메시를 복원합니다.
         * @param[in] Path 읽을 .masset 파일의 경로입니다.
         * @param[out] Error 실패 원인을 받을 오류 문자열입니다.
         * @return 요청한 처리를 완료하면 true, 실패하면 false입니다. 실패하면 호출한 쪽이 BuildNavigation으로 되돌아가야 합니다.
         */
        virtual bool LoadNavMesh(const std::filesystem::path& Path, Core::FString& Error) {
            (void)Path;
            Error = "This navigation system cannot load a nav mesh asset";

            return false;
        }

        /**
         * @brief 이 월드의 내비메시를 담아 둘 에셋 경로를 알려 줍니다.
         * @details 에디터가 장면을 열거나 저장할 때 넣어 줍니다. 경로가 있으면 에디터 월드에서 내비메시를 구울 때마다
         *          그 결과를 에셋에 남겨, 다음 실행과 PIE가 다시 굽지 않게 합니다.
         * @param[in] Path 내비메시를 저장할 .masset 경로이며, 빈 경로이면 저장하지 않습니다.
         */
        virtual void SetNavMeshAssetPath(const std::filesystem::path& Path) {
            (void)Path;
        }

        /**
         * @brief 내비메시가 이미 준비되어 다시 구울 필요가 없는지 반환합니다.
         * @return 구워져 있거나 에셋에서 복원했으면 true, 그렇지 않으면 false입니다.
         */
        virtual bool IsNavMeshReady() const {
            return false;
        }
    };

}
