/**
 * @file NavCoordinates.h
 * @brief Macaw 좌표계(Z-up)와 Recast 좌표계(Y-up) 사이의 점·법선·삼각형 순서 변환입니다.
 * @ingroup Engine
 * 규약 (Day 3부터는 4명 합의 없이 수정하지 않습니다)
 * - 점 변환은 언리얼 RecastHelpers.cpp의 Unreal2RecastPoint (−x, z, −y)와 Recast2UnrealPoint (−x, −z, y)를 따릅니다.
 * - 이 변환은 거울 변환(행렬식 −1)이라 cross(B − A, C − A)의 방향이 뒤집힙니다.
 *   Macaw에서 위를 향한 면은 외적 Z가 양수이므로, Recast에 넘길 때 삼각형마다 B와 C를 교환해야 Y 성분이 양수가 됩니다.
 * - 교환은 Recast/Detour에 넘기기 직전에 복사본에서 합니다. 렌더러가 쓰는 원본 인덱스는 바꾸지 않습니다.
 */

#pragma once

#include "Core/Types.h"
#include "Core/Math/FVector.h"

#include <cassert>
#include <cstddef>
#include <utility>

namespace Engine {

    /**
     * @brief Macaw(Z-up) 벡터를 Recast(Y-up) 벡터로 바꿉니다. 점과 법선 모두에 사용합니다.
     * @param[in] V Macaw 좌표계의 벡터입니다.
     * @return (−x, z, −y)로 바꾼 Recast 좌표계의 벡터입니다.
     */
    inline FVector ToYUp(const FVector& V) {
        return {-V.x, V.z, -V.y};
    }

    /**
     * @brief Recast(Y-up) 벡터를 Macaw(Z-up) 벡터로 되돌립니다. ToYUp의 역변환입니다.
     * @param[in] V Recast 좌표계의 벡터입니다.
     * @return (−x, −z, y)로 바꾼 Macaw 좌표계의 벡터입니다.
     */
    inline FVector FromYUp(const FVector& V) {
        return {-V.x, -V.z, V.y};
    }

    /**
     * @brief 삼각형 인덱스 배열을 복사하고 삼각형마다 두 번째와 세 번째 인덱스를 교환합니다.
     * @param[in] Indices 세 개 단위로 삼각형을 이루는 Macaw 인덱스 배열입니다. 수정하지 않습니다.
     * @return Recast에 넘길 순서로 바꾼 새 인덱스 배열입니다.
     */
    inline Core::TArray<Uint32> ToYUpIndices(const Core::TArray<Uint32>& Indices) {
        assert(Indices.size() % 3 == 0 && "ToYUpIndices: index count must be a multiple of 3");

        Core::TArray<Uint32> Result{Indices};

        for (std::size_t Triangle{}; Triangle + 2 < Result.size(); Triangle += 3) {
            std::swap(Result[Triangle + 1], Result[Triangle + 2]);
        }

        return Result;
    }

}
