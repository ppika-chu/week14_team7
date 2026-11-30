/**
 * @file FShadowDepthPass.cpp
 * @brief 그림자를 드리우는 메시를 깊이 전용 파이프라인으로 아틀라스 타일에 기록하는 메시 패스입니다.
 * @ingroup Renderer
 */

#include "Core/Types.h"
#include "Asset/USkeletalMesh.h"
#include "FShadowDepthPass.h"

#include "FScenePrimitive.h"
#include "Renderer/Renderer.h"
#include "FLandscapeResources.h"
#include "Asset/UStaticMesh.h"
#include "Asset/UMaterial.h"

#include <utility>

namespace Renderer {

    bool Renderer::FShadowDepthPass::Initialize() {
        decltype(mRasterizers) Rasterizers{};
        D3D11_RASTERIZER_DESC Description{};
        Description.FillMode = D3D11_FILL_SOLID;
        Description.CullMode = D3D11_CULL_NONE;
        Description.DepthClipEnable = true;
        Description.ScissorEnable = true;
        Description.DepthBiasClamp = 0.005f;

        for (Index_t DepthLevel{}; DepthLevel < Rasterizers.size(); ++DepthLevel) {
            Description.DepthBias = static_cast<INT>(DepthLevel) * Engine::ShadowDepthBiasStep;
            auto& SlopeRasterizers{Rasterizers[DepthLevel]};

            for (Index_t SlopeLevel{}; SlopeLevel < SlopeRasterizers.size(); ++SlopeLevel) {
                Description.SlopeScaledDepthBias = static_cast<float>(SlopeLevel) * Engine::ShadowSlopeBiasStep;

                if (FAILED(mDevice->CreateRasterizerState(&Description, SlopeRasterizers[SlopeLevel].GetAddressOf()))) {
                    return false;
                }
            }
        }

        mRasterizers = std::move(Rasterizers);

        return true;
    }

    ID3D11RasterizerState* Renderer::FShadowDepthPass::GetRasterizer(Engine::EShadowBiasPreset DepthPreset, Engine::EShadowBiasPreset SlopePreset) const {
        return mRasterizers[static_cast<Uint32>(DepthPreset)][static_cast<Uint32>(SlopePreset)].Get();
    }

    /**
     * @brief 깊이 전용 입력 레이아웃을 쓰는 그림자 깊이 패스 종류를 반환합니다.
     */
    Renderer::EMeshPass Renderer::FShadowDepthPass::GetType() const {
        return Renderer::EMeshPass::ShadowDepth;
    }

    /**
     * @brief 모든 드로가 공유할 깊이 전용 파이프라인을 조회합니다.
     */
    bool Renderer::FShadowDepthPass::BeginCommands(const Engine::FSceneViewFamily&) {
        mPipeline = mRenderer->GetDepthPipeline();

        return mPipeline != nullptr;
    }

    /**
     * @brief 그림자를 드리우는 프리미티브만 대상으로 합니다.
     */
    bool Renderer::FShadowDepthPass::Includes(const Renderer::FScenePrimitive& Primitive, const Engine::FSceneViewFamily&) const {
        return Primitive.mProxy.mCastShadow;
    }

    /**
     * @brief SubMesh마다 머티리얼 없이 깊이 전용 파이프라인 드로를 추가합니다.
     */
    void Renderer::FShadowDepthPass::AddCommands(const Renderer::FScenePrimitive& Primitive, Asset::UStaticMesh& Mesh, const Engine::FSceneViewFamily&, Core::TArray<Renderer::FMeshDrawCommand>& Commands, const Engine::FParticleMeshBatch*) {
        const bool Skinned{Primitive.mProxy.mSkeletalMesh != nullptr};
        Renderer::FMaterialPipeline* SurfacePipeline{Skinned ? mRenderer->GetDepthPipeline(true) : mPipeline};

        if (SurfacePipeline == nullptr) {
            return;
        }

        const auto& SubMeshes{Mesh.GetMeshData().GetSubMeshes()};

        for (Index_t SubMeshIndex{}; SubMeshIndex < SubMeshes.size(); ++SubMeshIndex) {
            const Asset::FSubMesh& SubMesh{SubMeshes[SubMeshIndex]};
            Asset::UMaterial* Material{ResolveMaterial(Primitive, SubMesh.GetMaterialIndex(), nullptr, nullptr)};

            if (Material != nullptr && Material->GetBlendMode() != Asset::EBlendMode::Opaque) {
                continue;
            }

            // 천 섹션은 그림자도 입자 위치로 옮긴 모양으로 그립니다.
            const Index_t ClothAssetIndex{GetClothAssetIndex(Primitive, SubMeshIndex)};
            Renderer::FMaterialPipeline* Pipeline{ClothAssetIndex != InvalidIndex ? mRenderer->GetDepthPipeline(true, true) : SurfacePipeline};

            if (Pipeline == nullptr) {
                continue;
            }

            Commands.emplace_back(Pipeline, nullptr, &Mesh, &Primitive, SubMesh.GetFirstIndex(), SubMesh.GetIndexCount(), ClothAssetIndex);
        }
    }

    /**
     * @brief 불투명 패스와 같은 모양으로, 머티리얼 없이 공유 인덱스 버퍼에서 고른 LOD의 구간을 그립니다.
     * @details 그림자를 드리울지는 Includes(mCastShadow)가 이미 걸렀습니다. 실행부는 mMesh가 없고 mLandscape가 있으면 지형 버퍼를 바인딩합니다.
     *          LOD는 빛이 아니라 카메라(Family.mView) 기준으로 골라 불투명 패스와 같게 합니다. 다르면 표면과 그림자 모양이 어긋납니다.
     */
    void Renderer::FShadowDepthPass::AddLandscapeCommands(const Renderer::FScenePrimitive& Primitive, const Engine::FSceneViewFamily& Family, Core::TArray<Renderer::FMeshDrawCommand>& Commands) {
        const Renderer::FLandscapeResources* Resources{mRenderer->GetLandscapeResources()};
        Renderer::FMaterialPipeline* Pipeline{mRenderer->GetDepthPipeline(false, false, true)};

        if (Resources == nullptr || Pipeline == nullptr) {
            return;
        }

        const Int32 Lod{Renderer::FLandscapeResources::ComputeLod(Primitive.mProxy.mBounds, Family.mView, mRenderer->GetLandscapeLodSettings())};
        const Renderer::FLandscapeLodRange Range{Resources->GetLodRange(Lod)};

        if (Range.mIndexCount == 0) {
            return;
        }

        Commands.emplace_back(Pipeline, nullptr, nullptr, &Primitive, Range.mFirstIndex, Range.mIndexCount);
    }

}
