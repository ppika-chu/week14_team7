/**
 * @file LandscapeTriangles.h
 * @brief 하이트맵 격자 범위를 삼각형 인덱스로 바꾸는 유일한 함수입니다.
 * @ingroup Engine
 * 규약 (Day 3부터는 4명 합의 없이 수정하지 않습니다)
 * - 렌더 인덱스 버퍼와 Recast 입력이 모두 이 함수를 씁니다. 그래서 대각선과 와인딩이 한 곳에서 정해집니다.
 * - 대각선: 칸 (x, y)는 (x, y)-(x + 1, y + 1)로 나눕니다(FHeightmapData::TryGetInterpolatedLocalHeight와 같은 분할).
 * - 와인딩: 위를 향한 면의 cross(B − A, C − A).z가 양수입니다. Recast에 넘길 때는 ToYUpIndices로 B·C를 교환합니다.
 */

#pragma once

#include "Core/Types.h"

namespace Engine {

    /**
     * @brief 격자 범위의 칸마다 삼각형 두 개(인덱스 6개)를 덧붙입니다.
     * @details 칸 (x, y)의 Q11 번호는 i = (Y0 + y) × RowStride + (X0 + x)이고, 덧붙이는 순서는
     *          i, i + 1, i + RowStride + 1 (Q11·Q21·Q22)과 i + RowStride + 1, i + RowStride, i (Q22·Q12·Q11)입니다.
     *          렌더는 (0, 0, 64, 64, 65)로 컴포넌트 로컬 번호를, Recast는 (0, 0, W − 1, H − 1, W)로 지형 전체 번호를 만듭니다.
     * @param[in] X0 번호를 매길 정점 격자에서 첫 칸의 X입니다.
     * @param[in] Y0 번호를 매길 정점 격자에서 첫 칸의 Y입니다.
     * @param[in] QuadsX X 방향 칸 수이며 1 이상이어야 합니다.
     * @param[in] QuadsY Y 방향 칸 수이며 1 이상이어야 합니다.
     * @param[in] RowStride 정점 격자 한 줄의 정점 수이며 X0 + QuadsX + 1 이상이어야 합니다.
     * @param[in,out] OutIndices 인덱스를 뒤에 덧붙일 배열입니다. 기존 내용은 지우지 않습니다.
     */
    void BuildLandscapeTriangles(Int32 X0, Int32 Y0, Int32 QuadsX, Int32 QuadsY, Int32 RowStride, Core::TArray<Uint32>& OutIndices);

}
