/**
 * @file FLandscapeResources.cpp
 * @brief 모든 지형 컴포넌트가 함께 쓰는 인덱스 버퍼입니다.
 * @ingroup Renderer
 */

#include "FLandscapeResources.h"
#include "Asset/UTexture2D.h"
#include "Engine/Landscape/FLandscapeRenderData.h"
#include "Core/Base/ErrorHandler.h"
#include "Engine/Landscape/LandscapeTriangles.h"
#include "Engine/Landscape/ULandscapeComponent.h"
#include "Engine/FSceneView.h"
#include "Engine/Landscape/FLandscapeRenderData.h"
#include "Engine/FSceneViewFamily.h"
#include "FMeshPass.h"
#include "FScene.h"
#include "FScenePrimitive.h"
#include "RendererStats.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <optional>
#include <span>
#include <tuple>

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
        Renderer::RendererStats::LandscapeIndexRanges.Set(static_cast<double>(Ranges.size()));

        // 디버그 오버레이(A4)의 상태: 반투명 섞기, 깊이 읽기만, 깊이를 카메라 쪽으로 살짝 당기는 래스터라이저 2개
        D3D11_BLEND_DESC Blend{};
        Blend.RenderTarget[0].BlendEnable = true;
        Blend.RenderTarget[0].SrcBlend = D3D11_BLEND_SRC_ALPHA;
        Blend.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
        Blend.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
        Blend.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
        Blend.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
        Blend.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
        Blend.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;

        D3D11_DEPTH_STENCIL_DESC Depth{};
        Depth.DepthEnable = true;
        Depth.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
        Depth.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;

        // 값은 렌더러의 디버그 메시 래스터라이저(Renderer.cpp의 DebugMeshRasterizer)와 같습니다.
        D3D11_RASTERIZER_DESC Rasterizer{};
        Rasterizer.FillMode = D3D11_FILL_SOLID;
        Rasterizer.CullMode = D3D11_CULL_NONE;
        Rasterizer.DepthClipEnable = true;
        Rasterizer.DepthBias = -2;
        Rasterizer.SlopeScaledDepthBias = -1.0f;
        Rasterizer.DepthBiasClamp = -0.00005f;

        D3D11_RASTERIZER_DESC WireRasterizer{Rasterizer};
        WireRasterizer.FillMode = D3D11_FILL_WIREFRAME;
        WireRasterizer.AntialiasedLineEnable = true;

        if (!mDebugConstants.Create(Device, Error) || FAILED(Device->CreateBlendState(&Blend, mDebugBlend.GetAddressOf())) || FAILED(Device->CreateDepthStencilState(&Depth, mDebugDepth.GetAddressOf())) || FAILED(Device->CreateRasterizerState(&Rasterizer, mDebugSolidRasterizer.GetAddressOf())) || FAILED(Device->CreateRasterizerState(&WireRasterizer, mDebugWireRasterizer.GetAddressOf()))) {
            Core::ErrorHandler::Report("Landscape", "Cannot create the landscape debug overlay states: " + Error, Core::ErrorHandler::EErrorLevel::Error);

            return false;
        }

        D3D11_SAMPLER_DESC Sampler{};
        Sampler.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        Sampler.AddressU = Sampler.AddressV = Sampler.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
        Sampler.MaxLOD = D3D11_FLOAT32_MAX;
        
        return SUCCEEDED(Device->CreateSamplerState(&Sampler, mSplatSampler.GetAddressOf())) && mLayerBuffer.Create(Device, Error);
    }

    void FLandscapeResources::BindLayers(
        ID3D11Device* Device,
        ID3D11DeviceContext* Context,
        const Engine::FLandscapeLayerTextures* Textures,
        const FVector4& TileSizes) {
        Core::TStaticArray<ID3D11ShaderResourceView*, Engine::FLandscapeLayerTextures::SlotCount> Resources{};

        if (Textures != nullptr) {
            for (size_t Index{}; Index < Resources.size(); ++Index) {
                auto* Texture{Textures->mSlots[Index].Get()};
                if (Texture != nullptr && Texture->CreateResources(Device)) {
                    Resources[Index] = Texture->GetShaderResourceView();
                }
            }
        }

        Context->PSSetShaderResources(20, static_cast<UINT>(Resources.size()), Resources.data());
        Context->PSSetSamplers(2, 1, mSplatSampler.GetAddressOf());
        Context->VSSetShaderResources(20, static_cast<UINT>(Resources.size()), Resources.data());
        Context->VSSetSamplers(2, 1, mSplatSampler.GetAddressOf());
        
        const FLayerConstants Constants{
            TileSizes,
            {float(Resources[1] != nullptr), float(Resources[2] != nullptr),
             float(Resources[3] != nullptr), float(Resources[4] != nullptr)},
            {float(Resources[5] != nullptr), float(Resources[6] != nullptr),
             float(Resources[7] != nullptr), float(Resources[8] != nullptr)}};

        if (mUploadedConstants != Constants) {
            mLayerBuffer.Update(Context, Constants);
            mUploadedConstants = Constants;
        }
        mLayerBuffer.Bind(Context, RenderCore::EShaderStage::Vertex | RenderCore::EShaderStage::Pixel, 6);
    }

    bool Renderer::FLandscapeResources::CreateShaders(ID3D11Device* Device, std::span<const Uint8> VertexCode, std::span<const Uint8> PixelCode) {
        Microsoft::WRL::ComPtr<ID3D11VertexShader> Vertex{};
        Microsoft::WRL::ComPtr<ID3D11PixelShader> Pixel{};
        Microsoft::WRL::ComPtr<ID3D11InputLayout> Layout{};

        // Engine::FLandscapeVertex(32바이트)에서 위치(0번 바이트)만 읽습니다. 정점 버퍼는 본 패스와 같은 것을 슬롯 0에 묶습니다.
        constexpr D3D11_INPUT_ELEMENT_DESC Elements[]{{"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0}};

        if (FAILED(Device->CreateVertexShader(VertexCode.data(), VertexCode.size(), nullptr, Vertex.GetAddressOf())) || FAILED(Device->CreatePixelShader(PixelCode.data(), PixelCode.size(), nullptr, Pixel.GetAddressOf())) || FAILED(Device->CreateInputLayout(Elements, 1, VertexCode.data(), VertexCode.size(), Layout.GetAddressOf()))) {
            return false;
        }

        mDebugVertexShader = std::move(Vertex);
        mDebugPixelShader = std::move(Pixel);
        mDebugInputLayout = std::move(Layout);

        return true;
    }

    Uint32 Renderer::FLandscapeResources::RenderDebug(ID3D11DeviceContext* Context, const Renderer::FScene& Scene, const Engine::FSceneViewFamily& Family) const {
        const bool Coloration{Family.mShowFlags.mLandscapeLODColoration};
        const bool Wireframe{Family.mShowFlags.mLandscapeWireframe};

        if ((!Coloration && !Wireframe) || mDebugVertexShader == nullptr || mDebugPixelShader == nullptr) {
            return 0;
        }

        // 언리얼 BaseEngine.ini LODColorationColors의 앞 4개(흰, 빨, 초, 파)에 알파 0.35, 와이어프레임은 파랑
        constexpr float Alpha{0.35f};
        const Core::TStaticArray<FVector4, LodCount> LodColors{FVector4{1.0f, 1.0f, 1.0f, Alpha}, FVector4{1.0f, 0.0f, 0.0f, Alpha}, FVector4{0.0f, 1.0f, 0.0f, Alpha}, FVector4{0.0f, 0.0f, 1.0f, Alpha}};
        const FVector4 WireColor{0.0f, 0.0f, 1.0f, 1.0f};

        Context->IASetInputLayout(mDebugInputLayout.Get());
        Context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        Context->VSSetShader(mDebugVertexShader.Get(), nullptr, 0);
        Context->PSSetShader(mDebugPixelShader.Get(), nullptr, 0);
        Context->OMSetBlendState(mDebugBlend.Get(), nullptr, 0xFFFFFFFF);
        Context->OMSetDepthStencilState(mDebugDepth.Get(), 0);
        mDebugConstants.Bind(Context, RenderCore::EShaderStage::Pixel, 5);
        mIndexBuffer.Bind(Context);

        Uint32 DrawCalls{};

        for (const Renderer::FScenePrimitive& Primitive : Scene.GetPrimitives()) {
            if (Primitive.mProxy.mLandscape == nullptr || !Primitive.mLandscapeVertices.IsCreated() || !Primitive.mObjectBuffer.IsCreated() || !Renderer::FMeshPass::IsVisible(Family.mView.mViewProjection, Primitive.mProxy.mBounds)) {
                continue;
            }

            // 본 패스와 같은 구간이라 스티칭된 경계 칸도 와이어프레임에 그대로 보입니다.
            const Renderer::FLandscapeLodRange Range{GetLodRange(Primitive.mLandscapeLod, Primitive.mLandscapeMask)};

            if (Range.mIndexCount == 0) {
                continue;
            }

            Primitive.mLandscapeVertices.Bind(Context, 0);
            Primitive.mObjectBuffer.Bind(Context, RenderCore::EShaderStage::Vertex, 0);

            if (Coloration) {
                Context->RSSetState(mDebugSolidRasterizer.Get());
                mDebugConstants.Update(Context, LodColors[static_cast<Index_t>(std::clamp(Primitive.mLandscapeLod, 0, LodCount - 1))]);
                Context->DrawIndexed(Range.mIndexCount, Range.mFirstIndex, 0);
                ++DrawCalls;
            }

            if (Wireframe) {
                Context->RSSetState(mDebugWireRasterizer.Get());
                mDebugConstants.Update(Context, WireColor);
                Context->DrawIndexed(Range.mIndexCount, Range.mFirstIndex, 0);
                ++DrawCalls;
            }
        }

        return DrawCalls;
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

    void Renderer::FLandscapeResources::UpdateLods(const Renderer::FScene& Scene, const Engine::FSceneView& View, const RenderCore::FLandscapeLodSettings& Settings, bool Stitching) {
        constexpr Int32 Quads{Engine::ULandscapeComponent::ComponentSizeQuads};

        // (지형, 시작 칸 X, 시작 칸 Y) → 목록 번호. 이웃은 시작 칸이 ±64인 같은 지형의 컴포넌트입니다.
        using FKey = std::tuple<std::uintptr_t, Int32, Int32>;
        std::map<FKey, Index_t> Grid{};
        Core::TArray<const Renderer::FScenePrimitive*> Components{};
        Core::TArray<Int32> Lods{};

        for (const Renderer::FScenePrimitive& Primitive : Scene.GetPrimitives()) {
            const Engine::FLandscapeRenderData* Data{Primitive.mProxy.mLandscape.get()};

            if (Data == nullptr) {
                continue;
            }

            Grid[{Data->mLandscapeKey, Data->mSectionBaseX, Data->mSectionBaseY}] = Components.size();
            Components.push_back(&Primitive);
            Lods.push_back(ComputeLod(Primitive.mProxy.mBounds, View, Settings));
        }

        // 왼, 오른, 아래, 위 순서. 마스크 비트 번호와 같습니다.
        constexpr Core::TStaticArray<std::pair<Int32, Int32>, 4> Offsets{{{-Quads, 0}, {Quads, 0}, {0, -Quads}, {0, Quads}}};

        const auto FindNeighbor{[&](Index_t Index, Index_t Side) -> std::optional<Index_t> {
            const Engine::FLandscapeRenderData& Data{*Components[Index]->mProxy.mLandscape};
            const auto Found{Grid.find({Data.mLandscapeKey, Data.mSectionBaseX + Offsets[Side].first, Data.mSectionBaseY + Offsets[Side].second})};

            return Found != Grid.end() ? std::optional<Index_t>{Found->second} : std::nullopt;
        }};

        // ② 이웃과 2단계 이상 차이 나면 거친 쪽을 이웃 + 1로 낮춥니다. 낮추기만 하므로 많아야 LodCount번 안에 멈춥니다.
        for (bool Changed{true}; Changed;) {
            Changed = false;

            for (Index_t Index = 0; Index < Components.size(); ++Index) {
                for (Index_t Side = 0; Side < Offsets.size(); ++Side) {
                    if (const std::optional<Index_t> Neighbor{FindNeighbor(Index, Side)}; Neighbor && Lods[Index] > Lods[*Neighbor] + 1) {
                        Lods[Index] = Lods[*Neighbor] + 1;
                        Changed = true;
                    }
                }
            }
        }

        // ③ 이웃이 나보다 거친 변의 비트를 켭니다. Stitching을 끄면 비트를 켜지 않아 경계에 틈이 그대로 보입니다.
        for (Index_t Index = 0; Index < Components.size(); ++Index) {
            Uint32 Mask{};

            for (Index_t Side = 0; Stitching && Side < Offsets.size(); ++Side) {
                if (const std::optional<Index_t> Neighbor{FindNeighbor(Index, Side)}; Neighbor && Lods[*Neighbor] > Lods[Index]) {
                    Mask |= 1u << Side;
                }
            }

            Components[Index]->mLandscapeLod = Lods[Index];
            Components[Index]->mLandscapeMask = Mask;
        }

        // Stat (마지막 뷰 기준). 지형 없는 씬이면 모두 0이 됩니다.
        Core::TStaticArray<Uint32, LodCount> LodCounts{};
        Uint32 Drawn{};
        Uint32 VertexBuffers{};

        for (Index_t Index = 0; Index < Components.size(); ++Index) {
            ++LodCounts[static_cast<Index_t>(std::clamp(Lods[Index], 0, LodCount - 1))];

            if (Renderer::FMeshPass::IsVisible(View.mViewProjection, Components[Index]->mProxy.mBounds)) {
                ++Drawn;
            }

            if (Components[Index]->mLandscapeVertices.IsCreated()) {
                ++VertexBuffers;
            }
        }

        Renderer::RendererStats::LandscapeTotal.Set(static_cast<double>(Components.size()));
        Renderer::RendererStats::LandscapeDrawn.Add(Drawn);
        Renderer::RendererStats::LandscapeVertexBuffers.Set(VertexBuffers);
        Renderer::RendererStats::LandscapeLod0.Set(LodCounts[0]);
        Renderer::RendererStats::LandscapeLod1.Set(LodCounts[1]);
        Renderer::RendererStats::LandscapeLod2.Set(LodCounts[2]);
        Renderer::RendererStats::LandscapeLod3.Set(LodCounts[3]);
    }

}
