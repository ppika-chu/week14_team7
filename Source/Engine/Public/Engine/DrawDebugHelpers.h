/**
 * @file DrawDebugHelpers.h
 * @brief 월드 좌표의 디버그 도형을 한 프레임 동안 표시합니다.
 * @ingroup Engine
 */

#pragma once

#include "Core/Literals/QuantityTypes.h"
#include "Core/Types.h"

struct FVector;

namespace Engine {

    class UEngine;
    class UWorld;

    /** @brief 지정한 월드의 모든 뷰포트에 시작점과 끝점을 잇는 선을 그립니다. 두께는 픽셀 단위입니다. */
    void DrawDebugLine(UWorld& World, const FVector& Start, const FVector& End, const FVector& Color,
                       bool DepthTest = true, float Thickness = 1.0f, float Opacity = 1.0f);

    /** @brief 월드 좌표의 중심과 반지름으로 세 평면에 원을 그려 구를 표시합니다. 두께는 픽셀 단위입니다. */
    void DrawDebugSphere(UWorld& World, const FVector& Center, Core::FLength Radius, const FVector& Color,
                         bool DepthTest = true, float Thickness = 1.0f, float Opacity = 1.0f);

    /** @brief 월드 좌표의 정점을 인덱스 세 개씩 연결해 한 프레임 동안 채워진 면으로 표시합니다. */
    void DrawDebugMesh(UWorld& World, const Core::TArray<FVector>& Vertices, const Core::TArray<Int32>& Indices,
                       const FVector& Color, bool DepthTest = true, float Opacity = 0.35f);

    /** @brief 모든 뷰포트의 그리기가 끝난 뒤 월드별 디버그 도형을 비웁니다. */
    void ClearWorldDebugDraw(const UEngine& Engine);

}
