/**
 * @file DrawDebugHelpers.cpp
 * @brief 디버그 그리기 요청을 해당 월드의 프레임 버퍼에 추가합니다.
 * @ingroup Engine
 */

#include "Engine/DrawDebugHelpers.h"
#include "Engine/Engine.h"
#include "Engine/UWorld.h"

namespace Engine {

    void DrawDebugLine(UWorld& World, const FVector& Start, const FVector& End, const FVector& Color,
                       bool DepthTest, float Thickness, float Opacity) {
        World.GetDebugDraw().DrawLine(Start, End, Color, DepthTest, Thickness, Opacity);
    }

    void ClearWorldDebugDraw(const UEngine& Engine) {
        for (const FWorldHandle Handle : Engine.GetWorldHandles()) {
            Engine.GetWorld(Handle)->GetDebugDraw().Clear();
        }
    }

}
