/**
 * @file RendererStats.h
 * @brief 렌더링과 그림자 패스의 드로·바인딩·메모리 통계 항목입니다.
 * @ingroup Renderer
 */

#pragma once

#include "Core/Stats.h"

namespace Renderer {

    namespace RendererStats {
        /**
         * @brief 제출한 메시 삼각형 수를 측정하는 통계 항목입니다.
         */
        extern Core::FStat Triangles;

        /**
         * @brief 파이프라인 바인딩 횟수를 측정하는 통계 항목입니다.
         */
        extern Core::FStat PipelineBinds;

        /**
         * @brief 머티리얼 바인딩 횟수를 측정하는 통계 항목입니다.
         */
        extern Core::FStat MaterialBinds;

        /**
         * @brief 메시 버퍼 바인딩 횟수를 측정하는 통계 항목입니다.
         */
        extern Core::FStat MeshBinds;

        /**
         * @brief 그림자 맵 면·캐스케이드 수를 측정하는 통계 항목입니다.
         */
        extern Core::FStat ShadowMaps;

        /**
         * @brief 그림자 깊이 패스의 드로 호출 수를 측정하는 통계 항목입니다.
         */
        extern Core::FStat ShadowDrawCalls;

        /**
         * @brief 그림자 해상도를 줄인 광원 수를 측정하는 통계 항목입니다.
         */
        extern Core::FStat ShadowReducedLights;

        /**
         * @brief 그림자 할당을 생략한 광원 수를 측정하는 통계 항목입니다.
         */
        extern Core::FStat ShadowDroppedLights;

        /**
         * @brief 그림자 맵 생성을 건너뛴 광원 수를 측정하는 통계 항목입니다.
         */
        extern Core::FStat ShadowSkippedLights;

        /**
         * @brief 깊이를 재사용한 그림자 타일 수를 측정하는 통계 항목입니다.
         */
        extern Core::FStat ShadowCachedTiles;

        /**
         * @brief 그림자 아틀라스의 전체 바이트 수를 측정하는 통계 항목입니다.
         */
        extern Core::FStat ShadowAtlasBytes;

        /**
         * @brief 그림자 타일의 할당 바이트 수를 측정하는 통계 항목입니다.
         */
        extern Core::FStat ShadowAllocatedBytes;

        /**
         * @brief 모든 뷰에 제출한 방향광 수를 측정하는 통계 항목입니다.
         */
        extern Core::FStat DirectionalLights;

        /**
         * @brief 모든 뷰에 제출한 점광원 수를 측정하는 통계 항목입니다.
         */
        extern Core::FStat PointLights;

        /**
         * @brief 모든 뷰에 제출한 스포트라이트 수를 측정하는 통계 항목입니다.
         */
        extern Core::FStat SpotLights;

        /**
         * @brief 모든 뷰에서 화면 안에 있어 그린 지형 컴포넌트 수의 합입니다(A1, "Landscape 23 / 64"의 23). 뷰포트가 둘이면 두 뷰의 값을 더합니다(Visible primitives와 같은 방식).
         */
        extern Core::FStat LandscapeDrawn;

        /**
         * @brief 마지막 뷰의 장면에 있는 지형 컴포넌트 수입니다("Landscape 23 / 64"의 64). 지형 없는 씬이면 0입니다.
         */
        extern Core::FStat LandscapeTotal;

        /**
         * @brief 마지막 뷰에서 LOD 0인 지형 컴포넌트 수입니다(팝핑 관찰용).
         */
        extern Core::FStat LandscapeLod0;

        /**
         * @brief 마지막 뷰에서 LOD 1인 지형 컴포넌트 수입니다.
         */
        extern Core::FStat LandscapeLod1;

        /**
         * @brief 마지막 뷰에서 LOD 2인 지형 컴포넌트 수입니다.
         */
        extern Core::FStat LandscapeLod2;

        /**
         * @brief 마지막 뷰에서 LOD 3인 지형 컴포넌트 수입니다.
         */
        extern Core::FStat LandscapeLod3;

        /**
         * @brief 마지막 뷰의 장면에 살아 있는 지형 정점 버퍼 수입니다(A5: 레벨 전환 뒤 처음과 같아야 함).
         */
        extern Core::FStat LandscapeVertexBuffers;

        /**
         * @brief 공유 인덱스 버퍼의 구간 수입니다. 렌더러가 엔진 시작 때 한 번 만들어 항상 64입니다(A5: 전환해도 그대로).
         */
        extern Core::FStat LandscapeIndexRanges;
    }

}
