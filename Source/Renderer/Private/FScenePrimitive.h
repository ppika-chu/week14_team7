/**
 * @file FScenePrimitive.h
 * @brief 렌더 장면의 프리미티브 프록시와 GPU 객체 상수 버퍼입니다.
 * @ingroup Renderer
 */

#pragma once

#include "Core/ReflectionMacros.h"
#include "Engine/FPrimitiveSceneProxy.h"
#include "Engine/Landscape/FLandscapeRenderData.h"
#include "FClothConstants.h"
#include "FObjectConstants.h"
#include "RenderCore/TConstantBuffer.h"
#include "RenderCore/TStructuredBuffer.h"
#include "RenderCore/TVertexBuffer.h"
#include "Core/Types.h"

#include <d3d11.h>
#include <memory>
#include <wrl/client.h>

namespace Renderer {

    /**
     * @brief 렌더 장면의 프리미티브 프록시와 GPU 객체 상수 버퍼입니다.
     * @ingroup Renderer
     */
    struct FScenePrimitive {
    public:
        /**
         * @brief 한 원소가 스키닝 행렬과 법선용 역전치 행렬인 본 팔레트 버퍼입니다.
         */
        using FSkinBuffer = RenderCore::TStructuredBuffer<Core::TStaticArray<FMatrix, 2>>;

        /**
         * @brief 천 에셋 하나의 입자 위치와 법선 버퍼입니다.
         */
        using FClothParticleBuffer = RenderCore::TStructuredBuffer<Renderer::FClothParticleGpu>;

        /**
         * @brief 천 에셋 하나를 그릴 때 정점 셰이더에 넘기는 GPU 자원입니다.
         */
        struct FClothResources {
            /**
             * @brief 기준 뼈 좌표의 입자 위치와 법선입니다.
             */
            FClothParticleBuffer mParticles{};

            /**
             * @brief 입자 좌표를 컴포넌트 좌표로 바꾸는 행렬과 섞는 비율입니다.
             */
            RenderCore::TConstantBuffer<Renderer::FClothConstants> mConstants{};
        };

        /**
         * @brief 엔진에서 복사한 프리미티브 프록시입니다.
         */
        Engine::FPrimitiveSceneProxy mProxy{};

        /**
         * @brief 객체별 GPU 상수 버퍼입니다.
         */
        RenderCore::TConstantBuffer<Renderer::FObjectConstants> mObjectBuffer{};

        /**
         * @brief 프리미티브 드로에 사용하는 월드·UV·그림자 상수의 CPU 사본입니다.
         */
        Renderer::FObjectConstants mObjectConstants{};

        /**
         * @brief 객체별 스키닝 행렬과 법선용 역전치 행렬을 담아 정점 셰이더에서 읽는 구조화 버퍼입니다.
         */
        FSkinBuffer mSkinBuffer{};

        /**
         * @brief 마지막으로 GPU에 업로드한 포즈 개정입니다.
         */
        Core::FRevision mUploadedPoseRevision{};

        /**
         * @brief 천 에셋 번호별 입자 버퍼와 천 상수입니다.
         */
        Core::TMap<Index_t, FClothResources> mClothResources{};

        /**
         * @brief 마지막으로 GPU에 업로드한 천 결과 개정입니다.
         */
        Core::FRevision mUploadedClothRevision{};

        /**
         * @brief 지형 컴포넌트의 정점 65×65 버퍼입니다. 인덱스는 FLandscapeResources 하나를 함께 씁니다.
         */
        RenderCore::TVertexBuffer<Engine::FLandscapeVertex, RenderCore::EBufferUpdate::Immutable> mLandscapeVertices{};

        /**
         * @brief 마지막으로 GPU에 올린 지형 정점 데이터입니다. 프록시의 mLandscape와 같은 객체면 다시 올리지 않습니다.
         */
        std::shared_ptr<const Engine::FLandscapeRenderData> mUploadedLandscape{};

        /**
         * @brief 이번 뷰에서 고른 지형 LOD(0 ~ 3)입니다. FLandscapeResources::UpdateLods가 뷰마다 채우고 지형 패스가 읽습니다.
         * @details 장면은 패스에 const로 넘어가므로 뷰마다 바뀌는 값만 mutable로 둡니다.
         */
        mutable Int32 mLandscapeLod{};

        /**
         * @brief 이번 뷰의 크랙 방지 마스크(0 ~ 15)입니다. 비트 0 = 왼, 1 = 오른, 2 = 아래, 3 = 위 이웃이 한 단계 거칩니다.
         */
        mutable Uint32 mLandscapeMask{};
    };

}
