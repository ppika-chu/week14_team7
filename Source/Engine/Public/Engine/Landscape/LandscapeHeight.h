/**
 * @file LandscapeHeight.h
 * @brief 월드 위치에서 지형 표면의 월드 높이를 묻는 질의입니다.
 * @ingroup Engine
 */

#pragma once

#include "Core/Math/FTransform.h"
#include "Engine/Landscape/FHeightmapData.h"

namespace Engine {

    /**
     * @brief 월드 위치 바로 아래(또는 위) 지형 표면의 월드 Z를 구합니다.
     * @details 월드 → 칸 좌표는 액터 트랜스폼의 역변환으로, 높이는 FHeightmapData::TryGetInterpolatedLocalHeight로 구합니다.
     *          로컬 Z(0~1)는 스케일 Z(높이 범위)를 곱하고 위치 Z(최저 높이)를 더해 월드 Z가 됩니다(UE LandscapeCollision.cpp:2703).
     * @param[in] Heightmap 지형의 하이트맵 데이터입니다.
     * @param[in] LandscapeTransform Landscape 액터의 월드 트랜스폼입니다.
     * @param[in] WorldLocation 높이를 물을 월드 위치이며 Z는 무시합니다.
     * @param[out] OutWorldZ 성공했을 때만 채워지는 표면의 월드 Z(m)입니다.
     * @return 위치가 지형 격자 안이면 true, 밖이면 false입니다.
     */
    bool GetLandscapeWorldHeight(const Engine::FHeightmapData& Heightmap, const FTransform& LandscapeTransform, const FVector& WorldLocation, float& OutWorldZ);

}
