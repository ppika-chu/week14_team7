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

#include <span>

namespace Renderer {

    bool Renderer::FLandscapeResources::Initialize(ID3D11Device* Device) {
        constexpr Int32 Quads{Engine::ULandscapeComponent::ComponentSizeQuads};
        Core::TArray<Uint32> Indices{};

        if (!Engine::BuildLandscapeTriangles(0, 0, Quads, Quads, 1, Indices)) {
            return false;
        }

        Core::FString Error{};

        if (!mIndexBuffer.Create(Device, std::span<const Uint32>{Indices}, Error)) {
            Core::ErrorHandler::Report("Landscape", "Cannot create the landscape index buffer: " + Error, Core::ErrorHandler::EErrorLevel::Error);

            return false;
        }

        mIndexCount = static_cast<Uint32>(Indices.size());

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

    const RenderCore::TIndexBuffer<Uint32>& Renderer::FLandscapeResources::GetIndexBuffer() const {
        return mIndexBuffer;
    }

    Uint32 Renderer::FLandscapeResources::GetIndexCount() const {
        return mIndexCount;
    }

}
