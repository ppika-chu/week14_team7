/**
 * @file UNavigationSystemBase.h
 * @brief 길찾기 결과 타입과, Engine 모듈이 내비 시스템을 부르는 창구입니다.
 * @ingroup Engine
 */

#pragma once

#include "Core/Types.h"
#include "Core/Math/FVector.h"
#include "Engine/AI/FNavAgentProperties.h"

#include <memory>

namespace Engine {

    /**
     * @brief 길찾기 질의의 결과 종류입니다.
     * @details 경로가 끝점까지 닿지 못한 "부분 경로"는 따로 값을 두지 않고 Success + FNavPath::mIsPartial로 나타냅니다.
     */
    enum class ENavigationQueryResult : Uint8 {
        /** @brief 아직 질의하지 않았습니다. */
        Invalid,
        /** @brief 질의 자체가 잘못됐습니다. 예: NavMesh가 없음. */
        Error,
        /** @brief 질의는 정상인데 경로가 없습니다. */
        Fail,
        /** @brief 경로를 찾았습니다. 끝점까지 닿지 못했을 수도 있습니다. */
        Success
    };

    /**
     * @brief 시작점부터 끝점까지 지나갈 점들의 목록입니다.
     */
    struct FNavPath {
    public:
        /** @brief 점이 2개 이상이어야 따라갈 수 있는 경로입니다. */
        bool IsValid() const { return mPathPoints.size() >= 2; }

    public:
        /** @brief 지나갈 월드 위치(Z-up, m)입니다. 첫 점은 시작점, 마지막 점은 도착점입니다. */
        Core::TArray<FVector> mPathPoints{};

        /** @brief 목표에 닿지 못해 가장 가까운 곳까지만 이어진 경로이면 true입니다. */
        bool mIsPartial{false};
    };

    /**
     * @brief 길찾기 질의 하나의 결과입니다.
     */
    struct FPathFindingResult {
    public:
        bool IsSuccessful() const { return mResult == ENavigationQueryResult::Success; }

        /** @brief 경로는 있지만 목표까지 닿지 못했으면 true입니다. */
        bool IsPartial() const { return mResult != ENavigationQueryResult::Error && mPath != nullptr && mPath->mIsPartial; }

    public:
        /** @brief 찾은 경로입니다. 경로 따라가기와 디버그 그리기가 함께 볼 수 있게 공유 포인터로 둡니다. */
        std::shared_ptr<FNavPath> mPath{};

        ENavigationQueryResult mResult{ENavigationQueryResult::Invalid};
    };

    /**
     * @brief Engine 모듈이 내비 시스템을 부르는 창구입니다.
     * @details 실제 구현(Recast·Detour)은 NavigationSystem 모듈에 있고, UWorld는 이 부모 포인터만 듭니다.
     */
    class UNavigationSystemBase {
    public:
        virtual ~UNavigationSystemBase() = default;

        /**
         * @brief Start에서 End까지 경로를 바로 찾아 돌려줍니다.
         * @param[in] Agent 경로를 걸을 에이전트입니다. 이 크기로 구운 NavMesh를 씁니다.
         * @param[in] Start 시작 월드 위치(Z-up, m)입니다.
         * @param[in] End 목표 월드 위치(Z-up, m)입니다.
         */
        virtual FPathFindingResult FindPathSync(const FNavAgentProperties& Agent, const FVector& Start, const FVector& End) = 0;
    };

}
