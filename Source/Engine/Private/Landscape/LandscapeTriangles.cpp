/**
 * @file LandscapeTriangles.cpp
 * @brief 칸마다 (x, y)-(x + 1, y + 1) 대각선으로 나눈 두 삼각형의 인덱스를 만듭니다.
 * @ingroup Engine
 */

#include "Engine/Landscape/LandscapeTriangles.h"

#include <cassert>
#include <cstddef>

namespace Engine {

    void BuildLandscapeTriangles(Int32 X0, Int32 Y0, Int32 QuadsX, Int32 QuadsY, Int32 RowStride, Core::TArray<Uint32>& OutIndices) {
        assert(X0 >= 0 && Y0 >= 0 && "BuildLandscapeTriangles: start cell must not be negative");
        assert(QuadsX >= 1 && QuadsY >= 1 && "BuildLandscapeTriangles: quad counts must be at least 1");
        assert(RowStride >= X0 + QuadsX + 1 && "BuildLandscapeTriangles: row stride is smaller than the row being indexed");

        const Uint32 Stride{static_cast<Uint32>(RowStride)};

        OutIndices.reserve(OutIndices.size() + static_cast<std::size_t>(QuadsX) * static_cast<std::size_t>(QuadsY) * 6);

        for (Int32 Y{}; Y < QuadsY; ++Y) {
            for (Int32 X{}; X < QuadsX; ++X) {
                const Uint32 I{static_cast<Uint32>(Y0 + Y) * Stride + static_cast<Uint32>(X0 + X)};

                // Q11·Q21·Q22
                OutIndices.push_back(I);
                OutIndices.push_back(I + 1);
                OutIndices.push_back(I + Stride + 1);

                // Q22·Q12·Q11
                OutIndices.push_back(I + Stride + 1);
                OutIndices.push_back(I + Stride);
                OutIndices.push_back(I);
            }
        }
    }

}
