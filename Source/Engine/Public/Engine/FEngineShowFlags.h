/**
 * @file FEngineShowFlags.h
 * @brief 뷰포트별 장면·보조 표시 필터를 정의합니다.
 * @ingroup Engine
 */

#pragma once

#include "Core/ReflectionMacros.h"

namespace Engine {

    /**
     * @brief 뷰포트마다 독립적으로 적용하는 장면 및 보조 표시 필터입니다.
     */
    struct FEngineShowFlags {
    public:
        /**
         * @brief 현재 뷰포트의 Scene Color에 높이 안개 후처리를 적용할지 나타냅니다.
         */
        bool mFog{true};

        /**
         * @brief 현재 뷰의 피사계 심도 후처리를 허용합니다.
         */
        bool mDepthOfField{true};

        /**
         * @brief 원근 뷰의 빈 배경에 기본 하늘을 그릴지 나타냅니다.
         */
        bool mSky{true};

        /**
         * @brief 현재 뷰포트의 Scene Color에 FXAA를 적용할지 나타냅니다.
         */
        bool mFXAA{true};

        /**
         * @brief 효과의 활성 여부와 독립적으로 에디터의 안개 아이콘을 표시할지 나타냅니다.
         */
        bool mFogIcons{true};

        /**
         * @brief 모든 장면 프리미티브의 표시 여부입니다.
         */
        bool mLightIcons{true};

        /**
         * @brief 현재 뷰에서 그림자 렌더링과 샘플링을 사용할지 나타냅니다.
         */
        bool mShadows{true};

        /**
         * @brief 광원 방향·반경·원뿔 보조선의 표시 여부입니다.
         */
        bool mLightVisualizers{true};

        /**
         * @brief 장면 프리미티브의 렌더링 여부입니다.
         */
        bool mPrimitives{true};

        /**
         * @brief 스프라이트와 Billboard의 표시 여부입니다.
         */
        bool mSprites{true};

        /**
         * @brief 장면 텍스트와 에디터 이름 표식의 표시 여부입니다.
         */
        bool mText{true};

        /**
         * @brief 월드 AABB 표시 여부입니다.
         */
        bool mBounds{};

        /**
         * @brief 물리 바디의 충돌 형상 표시 여부입니다.
         */
        bool mCollision{};

        /**
         * @brief 월드 그리드 표시 여부입니다.
         */
        bool mGrid{true};

        /**
         * @brief 월드 축 표시 여부입니다.
         */
        bool mAxes{true};

        /**
         * @brief 조명된 지형 위에 지금 LOD의 삼각형 선을 파란색으로 덧그릴지 나타냅니다(언리얼 Landscape.DebugViewMode 6, WireframeOnTop).
         */
        bool mLandscapeWireframe{};

        /**
         * @brief 지형 컴포넌트를 LOD 색(0 흰색, 1 빨강, 2 초록, 3 파랑)으로 반투명하게 덧칠할지 나타냅니다(언리얼 Landscape.DebugViewMode 5).
         */
        bool mLandscapeLODColoration{};

        /**
         * @brief 이웃과 LOD가 다른 경계를 거친 쪽에 맞춰 이어 붙일지(크랙 방지 마스크) 나타냅니다. 끄면 마스크를 0으로 두어 틈을 확인할 수 있습니다.
         */
        bool mLandscapeStitching{true};

        /**
         * @brief 내비메시 표시 여부?
         */
        bool mNavigation{};
    };

}
