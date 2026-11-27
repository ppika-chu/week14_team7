/**
 * @file FNavAgentProperties.h
 * @brief 이동 컴포넌트와 NavMesh 빌드가 함께 쓰는 에이전트 크기·등반 능력입니다.
 * @ingroup Engine
 */

#pragma once

namespace Engine {

    /**
     * @brief 에이전트의 크기와 오를 수 있는 경사·턱 높이입니다. 이동과 NavMesh가 같은 값을 써야 경로와 실제 이동이 어긋나지 않습니다.
     */
    struct FNavAgentProperties {
    public:
        /**
         * @brief 에이전트 캡슐 반지름(m)입니다. NavMesh는 벽에서 이만큼 떨어져 만들어집니다.
         */
        float mAgentRadius{0.4f};

        /**
         * @brief 에이전트 키(m)입니다. 천장이 이보다 낮은 곳은 걸을 수 없는 곳이 됩니다.
         */
        float mAgentHeight{1.8f};

        /**
         * @brief 걸을 수 있는 최대 경사(도)입니다.
         */
        float mAgentMaxSlope{45.0f};

        /**
         * @brief 걸어서 넘을 수 있는 최대 턱 높이(m)입니다.
         */
        float mAgentMaxStepHeight{0.4f};
    };
}
