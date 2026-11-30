/**
 * @file FLandscapeLodSettings.h
 * @brief 콘솔에서 조절하는 지형 LOD 문턱값을 정의합니다.
 * @ingroup RenderCore
 */

#pragma once

namespace RenderCore {

    /**
     * @brief 지형 컴포넌트의 화면 크기로 LOD를 고를 때 쓰는 문턱값입니다.
     * @details 언리얼 ALandscapeProxy의 LOD0ScreenSize, LODDistributionSetting(LandscapeRender.cpp:1510-1512)과 같은 역할입니다.
     *          문턱[0] = mLOD0ScreenSize, 문턱[n + 1] = 문턱[n] ÷ mLODDistribution입니다.
     *          예: 0.35, 2 → 0.35, 0.175, 0.0875. 화면 크기가 문턱[0] 이상이면 LOD 0, 문턱[1] 이상이면 LOD 1, … 그 아래는 마지막 LOD입니다.
     * @ingroup RenderCore
     */
    struct FLandscapeLodSettings {
    public:
        /**
         * @brief LOD 0을 유지하는 최소 화면 크기(경계 구 반지름 ÷ 화면 폭)입니다. 0보다 커야 합니다.
         */
        float mLOD0ScreenSize{0.35f};

        /**
         * @brief 다음 LOD 문턱 = 이전 문턱 ÷ 이 값입니다. 2면 거리 2배마다 한 단계입니다. 1.01 이상이어야 합니다(언리얼 LandscapeRender.cpp:1549, 1560과 같은 하한).
         */
        float mLODDistribution{2.0f};
    };

}
