/**
 * @file NavigationTypes.h
 * @brief 길 찾기 질의·결과·경로 객체와 내비 시스템 실행 모드입니다.
 * @ingroup Engine
 * 규약 (Day 3부터는 4명 합의 없이 수정하지 않습니다)
 * - 구조는 언리얼 NavigationTypes.h와 NavigationData.h를 따릅니다. 좌표는 Macaw 월드(Z-up, m)입니다.
 * - 경로는 공유 포인터로 주고받습니다. 길 찾기 구현은 내준 경로를 FNavPathWeakPtr로 기억하고,
 *   내비메시를 다시 빌드하면 Invalidate()를 부릅니다. 받은 쪽은 IsValid()가 false이면 같은 목표로 다시 길을 찾습니다.
 * - 결과가 Error이면 시스템이 아직 준비되지 않은 것이므로 잠시 뒤 다시 묻고, Fail이면 길이 없는 것이므로 포기합니다.
 */

#pragma once

#include "Core/Types.h"
#include "Core/Math/FVector.h"

#include <memory>

namespace Engine {

    /**
     * @brief 길 찾기 질의의 결과 상태입니다.
     */
    enum class ENavigationQueryResult {
        Invalid, ///< 아직 질의하지 않았습니다.
        Error,   ///< 시스템 쪽 문제입니다. 예: 내비메시가 아직 빌드되지 않았습니다.
        Fail,    ///< 길이 실제로 없습니다.
        Success  ///< 경로를 찾았습니다.
    };

    /**
     * @brief 내비 시스템이 속한 월드의 종류입니다.
     */
    enum class ENavigationSystemRunMode {
        Invalid,
        GameMode,
        EditorMode,
        PIEMode
    };

    /**
     * @brief 길 찾기 구현과 경로를 따라가는 쪽이 함께 들고 있는 경로 객체입니다.
     */
    struct FNavigationPath {
    public:
        /**
         * @brief 경로가 최신이고 따라갈 수 있는지 반환합니다.
         * @return 최신이고 점이 2개 이상이면 true입니다.
         */
        bool IsValid() const {
            return mUpToDate && mPathPoints.size() > 1;
        }

        /**
         * @brief 내비메시가 바뀌어 이 경로가 더 이상 최신이 아님을 표시합니다.
         */
        void Invalidate() {
            mUpToDate = false;
        }

    public:
        /**
         * @brief 시작점부터 끝점까지의 월드 위치 목록입니다.
         */
        Core::TArray<FVector> mPathPoints{};

        /**
         * @brief 경로를 만든 뒤 내비메시가 바뀌지 않았는지 여부입니다.
         */
        bool mUpToDate{true};
    };

    /** @brief 경로 객체의 수명을 함께 갖는 포인터입니다. */
    using FNavPathSharedPtr = std::shared_ptr<Engine::FNavigationPath>;

    /** @brief 경로 객체의 수명에 관여하지 않고 가리키기만 하는 포인터입니다. */
    using FNavPathWeakPtr = std::weak_ptr<Engine::FNavigationPath>;

    /**
     * @brief 길 찾기 질의입니다.
     */
    struct FPathFindingQuery {
        /**
         * @brief 출발 월드 위치입니다.
         */
        FVector mStart{};

        /**
         * @brief 목표 월드 위치입니다.
         */
        FVector mEnd{};
    };

    /**
     * @brief 길 찾기 결과 상태와 경로입니다.
     */
    struct FPathFindingResult {
    public:
        /**
         * @brief 경로를 찾았는지 반환합니다.
         * @return 결과가 Success이면 true입니다.
         */
        bool IsSuccessful() const {
            return mResult == Engine::ENavigationQueryResult::Success;
        }

    public:
        /**
         * @brief 찾은 경로입니다. 실패하면 nullptr입니다.
         */
        Engine::FNavPathSharedPtr mPath{};

        /**
         * @brief 질의 결과 상태입니다.
         */
        Engine::ENavigationQueryResult mResult{Engine::ENavigationQueryResult::Invalid};
    };

}
