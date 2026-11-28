/**
 * @file DrawDebugHelpers.cpp
 * @brief 디버그 그리기 요청을 해당 월드의 프레임 버퍼에 추가합니다.
 * @ingroup Engine
 */

#include "Engine/DrawDebugHelpers.h"
#include "Core/Literals/UnitLiterals.h"
#include "Engine/Engine.h"
#include "Engine/UWorld.h"

namespace Engine {

    void DrawDebugLine(UWorld& World, const FVector& Start, const FVector& End, const FVector& Color,
                       bool DepthTest, float Thickness, float Opacity) {
        World.GetDebugDraw().DrawLine(Start, End, Color, DepthTest, Thickness, Opacity);
    }

    void DrawDebugSphere(UWorld& World, const FVector& Center, Core::FLength Radius, const FVector& Color,
                         bool DepthTest, float Thickness, float Opacity) {
        using namespace Core::Literals;

        if (!Radius.IsFinite() || Radius <= 0_m) {
            return;
        }

        const FVector AxisX{1.0f, 0.0f, 0.0f};
        const FVector AxisY{0.0f, 1.0f, 0.0f};
        const FVector AxisZ{0.0f, 0.0f, 1.0f};

        FPrimitiveDrawInterface& Draw{World.GetDebugDraw()};
        Draw.DrawArc(Center, AxisX, AxisY, Radius, 0_rad, 1_turn, Color, DepthTest, Thickness, Opacity);
        Draw.DrawArc(Center, AxisX, AxisZ, Radius, 0_rad, 1_turn, Color, DepthTest, Thickness, Opacity);
        Draw.DrawArc(Center, AxisY, AxisZ, Radius, 0_rad, 1_turn, Color, DepthTest, Thickness, Opacity);
    }

    void DrawDebugMesh(UWorld& World, const Core::TArray<FVector>& Vertices, const Core::TArray<Int32>& Indices,
                       const FVector& Color, bool DepthTest, float Opacity) {
        World.GetDebugDraw().DrawTriangles(Vertices, Indices, Color, DepthTest, Opacity);
    }

    void ClearWorldDebugDraw(const UEngine& Engine) {
        for (const FWorldHandle Handle : Engine.GetWorldHandles()) {
            Engine.GetWorld(Handle)->GetDebugDraw().Clear();
        }
    }

}
