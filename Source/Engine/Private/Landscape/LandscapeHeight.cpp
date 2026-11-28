/**
 * @file LandscapeHeight.cpp
 * @brief 월드 위치 → 칸 좌표 → 삼각형 보간 → 월드 Z 순서로 지형 높이를 구합니다.
 * @ingroup Engine
 */

#include "Engine/Landscape/LandscapeHeight.h"

namespace Engine {

    bool GetLandscapeWorldHeight(const Engine::FHeightmapData& Heightmap, const FTransform& LandscapeTransform, const FVector& WorldLocation, float& OutWorldZ) {
        const FVector Grid{LandscapeTransform.InverseTransformPosition(WorldLocation)};
        float LocalHeight{};

        if (!Heightmap.TryGetInterpolatedLocalHeight(Grid.x, Grid.y, LocalHeight)) {
            return false;
        }

        OutWorldZ = LocalHeight * LandscapeTransform.mScale.z + LandscapeTransform.mLocation.z;

        return true;
    }

}
