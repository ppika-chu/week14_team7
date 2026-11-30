/**
 * @file FLandscapeResources.h
 * @brief 모든 지형 컴포넌트가 함께 쓰는 인덱스 버퍼입니다.
 * @ingroup Renderer
 */

#pragma once

#include "Core/Types.h"
#include "Core/Math/FVector4.h"
#include "RenderCore/TConstantBuffer.h"
#include "RenderCore/TIndexBuffer.h"

#include <d3d11.h>
#include <wrl/client.h>

namespace Engine {
    struct FLandscapeLayerTextures;
}

namespace Renderer {

    /**
     * @brief 지형 컴포넌트 하나(칸 64×64)의 삼각형 인덱스 버퍼입니다. Renderer가 하나만 만들어 모든 컴포넌트가 공유합니다.
     * @details 컴포넌트마다 정점 번호가 0 ~ 4224로 같아서(컴포넌트마다 자기 위치를 가짐) 인덱스 목록도 하나면 됩니다.
     *          언리얼 FLandscapeSharedBuffers(LandscapeRender.cpp:3308)와 같은 역할입니다. LOD(Step 2, 4, 8)는 나중에 여기에 버퍼를 더합니다.
     */
    class FLandscapeResources {
    public:
        /**
         * @brief BuildLandscapeTriangles(0, 0, 64, 64, 1)로 인덱스 24,576개를 만들어 GPU에 올립니다.
         * @param[in] Device 자원을 만들 장치입니다.
         * @return 성공하면 true입니다.
         */
        bool Initialize(ID3D11Device* Device);

        /**
         * @brief 공유 인덱스 버퍼입니다.
         */
        const RenderCore::TIndexBuffer<Uint32>& GetIndexBuffer() const;

        /**
         * @brief 그릴 인덱스 수입니다. 64 × 64 × 2 × 3 = 24,576입니다.
         */
        Uint32 GetIndexCount() const;

        void BindLayers(
            ID3D11Device* Device,
            ID3D11DeviceContext* Context,
            const Engine::FLandscapeLayerTextures* Textures,
            const FVector4& TileSizes);

    private:
        RenderCore::TIndexBuffer<Uint32> mIndexBuffer{};
        Microsoft::WRL::ComPtr<ID3D11SamplerState> mSplatSampler{};
        struct FLayerConstants {
            FVector4 mTileSizes{};
            FVector4 mActiveLayers{};
            FVector4 mActiveNormals{};
            bool operator==(const FLayerConstants&) const = default;
        };
        RenderCore::TConstantBuffer<FLayerConstants> mLayerBuffer{};
        FLayerConstants mUploadedConstants{};

        Uint32 mIndexCount{};
    };

}
