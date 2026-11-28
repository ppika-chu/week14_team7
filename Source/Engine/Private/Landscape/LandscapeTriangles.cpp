/**
 * @file LandscapeTriangles.cpp
 * @brief 지형 격자를 삼각형 인덱스 목록으로 바꿉니다.
 * @ingroup Engine
 */

#include "Engine/Landscape/LandscapeTriangles.h"

namespace Engine {

    bool BuildLandscapeTriangles(Int32 X0, Int32 Y0, Int32 X1, Int32 Y1, Int32 Step, Core::TArray<Uint32>& OutIndices) {
        if (X0 < 0 || Y0 < 0 || X1 <= X0 || Y1 <= Y0 || Step <= 0 || (X1 - X0) % Step != 0 || (Y1 - Y0) % Step != 0) {
            return false;
        }

        // 정점 버퍼 한 줄의 점 수입니다. Step이 2여도 버퍼에는 모든 점이 있으므로 65입니다(0 ~ 64 범위일 때).
        const auto Stride{static_cast<Uint32>(X1 - X0 + 1)};
        const auto Index{[X0, Y0, Stride](Int32 X, Int32 Y) { return static_cast<Uint32>(Y - Y0) * Stride + static_cast<Uint32>(X - X0); }};
        const auto CellsX{static_cast<Index_t>((X1 - X0) / Step)};
        const auto CellsY{static_cast<Index_t>((Y1 - Y0) / Step)};

        OutIndices.reserve(OutIndices.size() + CellsX * CellsY * 6);

        for (Int32 Y{Y0}; Y < Y1; Y += Step) {
            for (Int32 X{X0}; X < X1; X += Step) {
                // 예: Stride 65, 칸 (0, 0) → i00 0, i10 1, i11 66, i01 65
                const Uint32 I00{Index(X, Y)};
                const Uint32 I10{Index(X + Step, Y)};
                const Uint32 I11{Index(X + Step, Y + Step)};
                const Uint32 I01{Index(X, Y + Step)};

                // 오른쪽 아래 (0,0) (1,0) (1,1) — GetHeightAtLocation의 FX ≥ FY 쪽
                OutIndices.insert(OutIndices.end(), {I00, I10, I11});

                // 왼쪽 위 (0,0) (1,1) (0,1)
                OutIndices.insert(OutIndices.end(), {I00, I11, I01});
            }
        }

        return true;
    }

}
