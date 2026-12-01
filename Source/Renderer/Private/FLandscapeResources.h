/**
 * @file FLandscapeResources.h
 * @brief 모든 지형 컴포넌트가 함께 쓰는 인덱스 버퍼입니다.
 * @ingroup Renderer
 */

#pragma once

#include "Core/Types.h"
#include "Core/Math/FBox.h"
#include "Core/Math/FVector4.h"
#include "RenderCore/FLandscapeLodSettings.h"
#include "RenderCore/TConstantBuffer.h"
#include "RenderCore/TIndexBuffer.h"

namespace Engine {
    struct FSceneView;
    struct FSceneViewFamily;
}

namespace Renderer {
    class FScene;
}

#include <d3d11.h>
#include <span>
#include <wrl/client.h>

namespace Engine {
    struct FLandscapeLayerTextures;
}

namespace Renderer {

    /**
     * @brief 공유 인덱스 버퍼 안에서 LOD 하나가 차지하는 구간입니다. DrawIndexed(mIndexCount, mFirstIndex, 0)로 그립니다.
     */
    struct FLandscapeLodRange {
        /**
         * @brief 이 LOD의 첫 인덱스가 놓인 칸 번호입니다. 앞 LOD들의 인덱스 수를 더한 값입니다.
         */
        Uint32 mFirstIndex{};

        /**
         * @brief 이 LOD의 인덱스 수입니다. (64 ÷ Step)² × 2 × 3입니다.
         */
        Uint32 mIndexCount{};
    };

    /**
     * @brief 지형 컴포넌트 하나(칸 64×64)의 삼각형 인덱스 버퍼입니다. Renderer가 하나만 만들어 모든 컴포넌트가 공유합니다.
     * @details 컴포넌트마다 정점 번호가 0 ~ 4224로 같아서(컴포넌트마다 자기 위치를 가짐) 인덱스 목록도 하나면 됩니다.
     *          언리얼 FLandscapeSharedBuffers(LandscapeRender.cpp:3308)와 같은 역할입니다.
     *          LOD 0 ~ 3(Step 1, 2, 4, 8) × 크랙 방지 마스크 16가지 = 64개 구간을 버퍼 하나에 이어 붙입니다(인덱스 516,480개, 약 2MB).
     *          언리얼은 LOD마다 버퍼를 따로 두고 바꿔 끼우지만(LandscapeRender.cpp:2407), 우리는 정적 메시 서브메시처럼 한 버퍼의 구간(시작, 개수)을 고릅니다.
     *          마스크 0의 개수: LOD 0 24,576 / LOD 1 6,144 / LOD 2 1,536 / LOD 3 384. 마스크 15(네 변 모두 스티칭): 24,192 / 5,952 / 1,440 / 336.
     */
    class FLandscapeResources {
    public:
        /**
         * @brief LOD 단계 수입니다. LOD n의 Step은 2ⁿ(1, 2, 4, 8)입니다.
         */
        static constexpr Int32 LodCount{4};

        /**
         * @brief 크랙 방지 마스크 경우의 수입니다. 비트 0 = 왼(X=0), 1 = 오른(X=64), 2 = 아래(Y=0), 3 = 위(Y=64)이고, 1이면 그쪽 이웃이 한 단계 거칩니다.
         */
        static constexpr Uint32 MaskCount{16};

        /**
         * @brief LOD 0 ~ 3의 인덱스를 BuildLandscapeTriangles(0, 0, 64, 64, Step)로 차례로 덧붙여 GPU에 올립니다.
         * @param[in] Device 자원을 만들 장치입니다.
         * @return 성공하면 true입니다.
         */
        bool Initialize(ID3D11Device* Device);

        /**
         * @brief 공유 인덱스 버퍼입니다.
         */
        const RenderCore::TIndexBuffer<Uint32>& GetIndexBuffer() const;

        /**
         * @brief (LOD, 크랙 방지 마스크) 하나의 인덱스 구간입니다. 4 LOD × 16 마스크 = 64개 구간이 버퍼 하나에 이어 붙어 있습니다.
         * @param[in] Lod 0 ~ LodCount − 1입니다. 범위를 벗어나면 가장 가까운 LOD로 맞춥니다.
         * @param[in] Mask 0 ~ 15입니다. 0이면 스티칭 없는 보통 격자입니다.
         * @return Initialize 전이면 개수가 0인 구간입니다.
         */
        FLandscapeLodRange GetLodRange(Int32 Lod, Uint32 Mask = 0) const;

        /**
         * @brief 컴포넌트의 경계 구가 화면에서 차지하는 크기로 LOD를 고릅니다.
         * @details 언리얼 ComputeBoundsScreenRadiusSquared(SceneManagement.cpp:933-942)와 같은 식을 제곱근 없이 씁니다.
         *            화면 크기² = (0.5 × max(투영(0,0), 투영(1,1)) × 반지름)² ÷ max(1, 거리² × 투영(2,3))
         *          예: 시야각 60°(배율 0.866), 반지름 45.25, 거리 150 → 화면 크기 0.26 → 문턱 0.35 미만, 0.175 이상 → LOD 1.
         *          UpdateLods가 뷰마다 한 번 부르고, 결과를 불투명 패스와 그림자 패스가 함께 씁니다.
         * @param[in] Bounds 컴포넌트의 월드 경계 상자입니다.
         * @param[in] View LOD 기준이 되는 카메라입니다.
         * @param[in] Settings LOD 문턱값입니다.
         * @return 0 ~ LodCount − 1입니다.
         */
        static Int32 ComputeLod(const FBox& Bounds, const Engine::FSceneView& View, const RenderCore::FLandscapeLodSettings& Settings);

        /**
         * @brief 뷰 하나에 대해 모든 지형 컴포넌트의 LOD와 크랙 방지 마스크를 정해 프리미티브에 적습니다. 패스들이 명령을 만들기 전에 한 번 부릅니다.
         * @details ① 컴포넌트마다 ComputeLod
         *          ② 이웃(시작 칸 ± 64, 같은 지형)보다 2단계 이상 거칠면 이웃 + 1로 낮춤. 바뀌는 게 없을 때까지 반복
         *          ③ 이웃이 나보다 거칠면(②로 정확히 한 단계) 그 변의 비트를 켬
         *          예: A(0,0) LOD 0, B(64,0) LOD 1, C(0,64) LOD 1 → A의 마스크 = 오른 2 + 위 8 = 10.
         * @param[in] Scene 지형 프리미티브가 있는 장면입니다.
         * @param[in] View LOD 기준이 되는 카메라입니다.
         * @param[in] Settings LOD 문턱값입니다.
         * @param[in] Stitching false면 ③을 건너뛰어 모든 마스크를 0으로 둡니다(ShowFlag.LandscapeStitching, 틈 확인용).
         */
        static void UpdateLods(const Renderer::FScene& Scene, const Engine::FSceneView& View, const RenderCore::FLandscapeLodSettings& Settings, bool Stitching = true);

        /**
         * @brief 디버그 오버레이 셰이더(LandscapeDebug.hlsl)와 위치만 읽는 입력 배치를 만듭니다. 셰이더를 다시 컴파일할 때도 불립니다.
         * @param[in] Device 자원을 만들 장치입니다.
         * @param[in] VertexCode 컴파일한 정점 셰이더입니다.
         * @param[in] PixelCode 컴파일한 픽셀 셰이더입니다.
         * @return 성공하면 true입니다.
         */
        bool CreateShaders(ID3D11Device* Device, std::span<const Uint8> VertexCode, std::span<const Uint8> PixelCode);

        /**
         * @brief Show Flag가 켜져 있으면 조명된 지형 위에 LOD 색과 와이어프레임을 덧그립니다(A4).
         * @details 본 패스와 같은 (LOD, 마스크) 구간을 그려서, 와이어프레임에 스티칭된 경계 칸도 그대로 보입니다.
         *          깊이는 읽기만 하고 음수 깊이 보정으로 같은 면보다 살짝 앞에 그립니다.
         *          LOD 색은 언리얼 BaseEngine.ini의 LODColorationColors(0 흰색, 1 빨강, 2 초록, 3 파랑), 와이어프레임은 파랑(LandscapeRender.cpp:2754)입니다.
         *          호출 전에 뷰 상수(b1)와 장면 색·깊이 타깃이 묶여 있어야 합니다.
         * @param[in] Context 그릴 장치 문맥입니다.
         * @param[in] Scene 지형 프리미티브가 있는 장면입니다.
         * @param[in] Family 카메라와 Show Flag입니다.
         * @return 이번에 한 드로우 콜 수입니다.
         */
        Uint32 RenderDebug(ID3D11DeviceContext* Context, const Renderer::FScene& Scene, const Engine::FSceneViewFamily& Family) const;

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

        /**
         * @brief 디버그 오버레이 정점 셰이더입니다.
         */
        Microsoft::WRL::ComPtr<ID3D11VertexShader> mDebugVertexShader{};

        /**
         * @brief 디버그 오버레이 픽셀 셰이더입니다.
         */
        Microsoft::WRL::ComPtr<ID3D11PixelShader> mDebugPixelShader{};

        /**
         * @brief 지형 정점(32바이트) 중 위치(0번 바이트)만 읽는 입력 배치입니다.
         */
        Microsoft::WRL::ComPtr<ID3D11InputLayout> mDebugInputLayout{};

        /**
         * @brief LOD 색을 반투명하게 섞는 블렌드 상태입니다.
         */
        Microsoft::WRL::ComPtr<ID3D11BlendState> mDebugBlend{};

        /**
         * @brief 깊이를 읽기만 하고(같거나 가까우면 통과) 쓰지 않는 상태입니다.
         */
        Microsoft::WRL::ComPtr<ID3D11DepthStencilState> mDebugDepth{};

        /**
         * @brief LOD 색용: 면을 채우고 깊이를 카메라 쪽으로 살짝 당깁니다.
         */
        Microsoft::WRL::ComPtr<ID3D11RasterizerState> mDebugSolidRasterizer{};

        /**
         * @brief 와이어프레임용: 선으로 그리고 깊이를 카메라 쪽으로 살짝 당깁니다.
         */
        Microsoft::WRL::ComPtr<ID3D11RasterizerState> mDebugWireRasterizer{};

        /**
         * @brief 디버그 색 상수(b5)입니다.
         */
        RenderCore::TConstantBuffer<FVector4> mDebugConstants{};

        Core::TStaticArray<FLandscapeLodRange, LodCount * MaskCount> mLodRanges{};
    };

}
