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

    namespace {

        /**
         * @brief 거친 이웃과 닿는 경계의 홀수 정점을 바로 옆 짝수 정점으로 합치고, 넓이가 0이 된 삼각형을 버립니다.
         * @details 경계 정점은 XY로 한 직선 위에 있어서, 옆 정점으로 합쳐도 덮는 영역은 그대로이고 경계선만 거친 이웃과 같은 직선이 됩니다.
         *          예: Step 1, 오른쪽(X=64) 비트 → 정점 (64, 1) = 129번을 (64, 0) = 64번으로 바꿈.
         *              칸 (63~64, 0~2)의 삼각형 4개 중 1개가 넓이 0이 되어 3개(팬)가 남습니다.
         *          모서리 정점(0 또는 64)은 Step 1·2·4·8 모두에서 짝수 번째라 움직이지 않습니다.
         * @param[in,out] Indices BuildLandscapeTriangles로 만든 한 LOD의 인덱스입니다.
         * @param[in] Step 이 LOD의 Step입니다.
         * @param[in] Mask 비트 0 = 왼(X=0), 1 = 오른(X=64), 2 = 아래(Y=0), 3 = 위(Y=64). 1이면 그쪽 이웃이 한 단계 거칩니다.
         */
        void StitchEdges(Core::TArray<Uint32>& Indices, Int32 Step, Uint32 Mask) {
            constexpr Int32 Quads{Engine::ULandscapeComponent::ComponentSizeQuads};
            constexpr Int32 SizeVerts{Quads + 1};

            const auto Remap{[Step, Mask](Uint32 Vertex) {
                Int32 X{static_cast<Int32>(Vertex) % SizeVerts};
                Int32 Y{static_cast<Int32>(Vertex) / SizeVerts};
                const bool OddY{(Y / Step) % 2 == 1};
                const bool OddX{(X / Step) % 2 == 1};

                if (((Mask & 1u) != 0 && X == 0 && OddY) || ((Mask & 2u) != 0 && X == Quads && OddY)) {
                    Y -= Step;
                } else if (((Mask & 4u) != 0 && Y == 0 && OddX) || ((Mask & 8u) != 0 && Y == Quads && OddX)) {
                    X -= Step;
                }

                return static_cast<Uint32>(Y * SizeVerts + X);
            }};

            Core::TArray<Uint32> Result{};
            Result.reserve(Indices.size());

            for (Index_t Triangle = 0; Triangle + 2 < Indices.size(); Triangle += 3) {
                const Uint32 A{Remap(Indices[Triangle])};
                const Uint32 B{Remap(Indices[Triangle + 1])};
                const Uint32 C{Remap(Indices[Triangle + 2])};

                if (A != B && B != C && C != A) {
                    Result.insert(Result.end(), {A, B, C});
                }
            }

            Indices = std::move(Result);
        }

    }

    bool Renderer::FLandscapeResources::Initialize(ID3D11Device* Device) {
        constexpr Int32 Quads{Engine::ULandscapeComponent::ComponentSizeQuads};
        Core::TArray<Uint32> Indices{};
        Core::TStaticArray<Renderer::FLandscapeLodRange, LodCount * MaskCount> Ranges{};

        // (LOD, 마스크)마다 같은 배열 뒤에 덧붙입니다. 덧붙이기 직전의 길이가 그 구간의 시작 칸입니다.
        for (Int32 Lod = 0; Lod < LodCount; ++Lod) {
            const Int32 Step{1 << Lod};

            for (Uint32 Mask = 0; Mask < MaskCount; ++Mask) {
                Core::TArray<Uint32> Part{};

                if (!Engine::BuildLandscapeTriangles(0, 0, Quads, Quads, Step, Part)) {
                    return false;
                }

                if (Mask != 0) {
                    StitchEdges(Part, Step, Mask);
                }

                const auto First{static_cast<Uint32>(Indices.size())};
                Indices.insert(Indices.end(), Part.begin(), Part.end());
                Ranges[static_cast<Index_t>(Lod) * MaskCount + Mask] = {First, static_cast<Uint32>(Part.size())};
            }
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

    Renderer::FLandscapeLodRange Renderer::FLandscapeResources::GetLodRange(Int32 Lod, Uint32 Mask) const {
        return mLodRanges[static_cast<Index_t>(std::clamp(Lod, 0, LodCount - 1)) * MaskCount + (Mask & (MaskCount - 1))];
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
