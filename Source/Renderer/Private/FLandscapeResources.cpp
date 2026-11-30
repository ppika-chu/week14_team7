/**
 * @file FLandscapeResources.cpp
 * @brief 모든 지형 컴포넌트가 함께 쓰는 인덱스 버퍼입니다.
 * @ingroup Renderer
 */

#include "FLandscapeResources.h"
#include "Core/Base/ErrorHandler.h"
#include "Engine/Landscape/LandscapeTriangles.h"
#include "Engine/Landscape/ULandscapeComponent.h"
#include "Engine/FSceneView.h"

#include <algorithm>
#include <cmath>
#include <span>

namespace Renderer {

    bool Renderer::FLandscapeResources::Initialize(ID3D11Device* Device) {
        constexpr Int32 Quads{Engine::ULandscapeComponent::ComponentSizeQuads};
        Core::TArray<Uint32> Indices{};
        Core::TStaticArray<Renderer::FLandscapeLodRange, LodCount> Ranges{};

        // LOD마다 같은 배열 뒤에 덧붙입니다. 덧붙이기 직전의 길이가 그 LOD의 시작 칸입니다.
        for (Int32 Lod = 0; Lod < LodCount; ++Lod) {
            const Int32 Step{1 << Lod};
            const auto First{static_cast<Uint32>(Indices.size())};

            if (!Engine::BuildLandscapeTriangles(0, 0, Quads, Quads, Step, Indices)) {
                return false;
            }

            Ranges[static_cast<Index_t>(Lod)] = {First, static_cast<Uint32>(Indices.size()) - First};
        }

        Core::FString Error{};

        if (!mIndexBuffer.Create(Device, std::span<const Uint32>{Indices}, Error)) {
            Core::ErrorHandler::Report("Landscape", "Cannot create the landscape index buffer: " + Error, Core::ErrorHandler::EErrorLevel::Error);

            return false;
        }

        mLodRanges = Ranges;

        return true;
    }

    const RenderCore::TIndexBuffer<Uint32>& Renderer::FLandscapeResources::GetIndexBuffer() const {
        return mIndexBuffer;
    }

    Renderer::FLandscapeLodRange Renderer::FLandscapeResources::GetLodRange(Int32 Lod) const {
        return mLodRanges[static_cast<Index_t>(std::clamp(Lod, 0, LodCount - 1))];
    }

    Int32 Renderer::FLandscapeResources::ComputeLod(const FBox& Bounds, const Engine::FSceneView& View, const RenderCore::FLandscapeLodSettings& Settings) {
        // 경계 상자를 감싸는 구: 중심과 반지름(대각선의 절반)
        const FVector Center{(Bounds.mMinimum + Bounds.mMaximum) * 0.5f};
        const float Radius{std::sqrt((Bounds.mMaximum - Bounds.mMinimum).LengthSquared()) * 0.5f};

        // 원근이면 투영(2,3) = 1이라 거리²가 그대로, 직교면 0이라 거리가 빠집니다.
        const FMatrix& Projection{View.mProjection};
        const float DistanceSquared{(Center - View.mLocation).LengthSquared() * Projection(2, 3)};
        const float ScreenMultiple{0.5f * std::max(Projection(0, 0), Projection(1, 1))};
        const float ScreenSizeSquared{(ScreenMultiple * Radius) * (ScreenMultiple * Radius) / std::max(1.0f, DistanceSquared)};

        float Threshold{std::max(Settings.mLOD0ScreenSize, 0.0001f)};
        const float Distribution{std::max(Settings.mLODDistribution, 1.01f)};

        for (Int32 Lod = 0; Lod < LodCount - 1; ++Lod) {
            if (ScreenSizeSquared >= Threshold * Threshold) {
                return Lod;
            }

            Threshold /= Distribution;
        }

        return LodCount - 1;
    }

}
