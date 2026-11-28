/**
 * @file LandscapeTriangles.h
 * @brief 지형 격자를 삼각형 인덱스 목록으로 바꾸는 함수입니다. 렌더 인덱스 버퍼와 내비 입력이 같은 함수를 씁니다.
 * @ingroup Engine
 */

#pragma once

#include "Core/Types.h"

namespace Engine {

    /**
     * @brief 격자 범위 [X0, X1] × [Y0, Y1]을 Step 칸 간격으로 삼각형 인덱스 목록에 덧붙입니다.
     * @details 한 칸을 대각선 (0,0)→(1,1)로 나눠 두 삼각형을 만듭니다. FHeightmapData::GetHeightAtLocation과 같은 대각선이라
     *          화면에 보이는 면과 높이 질의가 칸 안쪽까지 일치합니다.
     *            오른쪽 아래 (0,0) (1,0) (1,1),  왼쪽 위 (0,0) (1,1) (0,1)
     *          감는 순서는 엔진 Plane 메시(PrimitiveMesh.cpp:64, 0 1 2 / 0 2 3)와 같아서 위에서 볼 때 앞면입니다.
     *          정점 번호는 (Y − Y0) × (X1 − X0 + 1) + (X − X0)입니다. 즉 정점 버퍼는 Step과 관계없이 범위 안의 모든 점을 1칸 간격으로 담고 있다고 봅니다.
     *          그래서 LOD(Step 2, 4, 8)는 같은 정점 버퍼에 인덱스만 바꿔 그릴 수 있습니다.
     *          예: 컴포넌트 하나 (0, 0, 64, 64, 1) → 정점 65×65, 삼각형 64×64×2 = 8,192개, 인덱스 24,576개.
     * @param[in] X0 범위 시작 X(격자점)입니다.
     * @param[in] Y0 범위 시작 Y(격자점)입니다.
     * @param[in] X1 범위 끝 X(격자점, 포함)입니다. X0보다 커야 합니다.
     * @param[in] Y1 범위 끝 Y(격자점, 포함)입니다. Y0보다 커야 합니다.
     * @param[in] Step 삼각형 한 변이 건너뛰는 칸 수입니다. (X1 − X0)와 (Y1 − Y0)를 나눠떨어뜨려야 합니다.
     * @param[in,out] OutIndices 인덱스를 뒤에 덧붙일 목록입니다. 실패하면 바뀌지 않습니다.
     * @return 범위와 Step이 올바르면 true입니다.
     */
    bool BuildLandscapeTriangles(Int32 X0, Int32 Y0, Int32 X1, Int32 Y1, Int32 Step, Core::TArray<Uint32>& OutIndices);

}
