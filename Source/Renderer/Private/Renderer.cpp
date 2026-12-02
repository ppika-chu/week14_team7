/**
 * @file Renderer.cpp
 * @brief Direct3D 11 렌더러와 프레임 제출을 제공합니다.
 * @ingroup Renderer
 */

#include "Core/Types.h"
#include "Renderer/Renderer.h"
#include "Asset/FAssetManager.h"
#include "RendererStats.h"
#include "Core/FilePath.h"
#include "Core/LoadingStatus.h"
#include "Core/Log/Log.h"
#include "Renderer/FLineVertex.h"
#include "Core/Math/FVector.h"
#include "Core/Math/FMatrix.h"
#include "Asset/FMeshData.h"
#include "Asset/USkeletalMesh.h"
#include "Engine/FSceneInterface.h"
#include "Engine/FRenderTarget.h"
#include "Engine/FDrawLine.h"
#include "Engine/FPrimitiveDrawInterface.h"
#include "Engine/FSceneViewFamily.h"
#include "Engine/EPrimitiveType.h"
#include "RenderCore/FRenderStats.h"
#include "FObjectConstants.h"
#include "Asset/UStaticMesh.h"
#include "Asset/UTexture2D.h"
#include "CoreUObject/Reflection/NewObject.h"
#include "Core/Base/ErrorHandler.h"
#include "RenderTarget.h"
#include "FScene.h"
#include "FMeshPassParameters.h"
#include "FMeshDrawCommand.h"
#include "FShadowDepthPass.h"
#include "FOpaqueMeshPass.h"
#include "FTranslucencyMeshPass.h"
#include "FDecalPass.h"
#include "FDeferredLightingPass.h"
#include "FMaterialPipeline.h"
#include "FShaderInstance.h"
#include "FLightingResources.h"
#include "FShadowResources.h"
#include "FPostProcessResources.h"
#include "FSkyResources.h"
#include "FGridResources.h"
#include "FLandscapeResources.h"
#include "FEditorMeshConstants.h"
#include "FTextRenderer.h"
#include "FSpriteRenderer.h"
#include "FParticleRenderer.h"
#include "Engine/Particles/FParticleRenderData.h"
#include "Engine/EditorMesh.h"
#include "Core/Math/FVector4.h"

#include <d3dcompiler.h>
#include <dxgi1_5.h>
#include <algorithm>
#include <span>
#include <cmath>
#include <cctype>

namespace Renderer {

    /**
     * @brief 이 구현 파일에서만 사용하는 내부 상태와 보조 함수입니다.
     */
    namespace {
        DEFINE_LOG_CATEGORY_STATIC(LogRenderer, Log, All);

        /**
         * @brief 보조 선분 정점 및 픽셀 셰이더의 내장 HLSL 소스입니다.
         */
        constexpr char LineShader[]{"Line.hlsl"};

        /**
         * @brief 기즈모의 월드 행렬 변환과 조명 없는 RGBA 출력을 수행하는 내장 HLSL 소스입니다.
         */
        constexpr char GizmoShader[]{"Gizmo.hlsl"};

    }

    /**
     * @brief FRenderer의 초기 상태와 전달받은 의존성을 구성합니다.
     */
    Renderer::FRenderer::FRenderer() = default;

    /**
     * @brief 객체의 수명을 끝내고 소유한 리소스를 정리합니다.
     */
    Renderer::FRenderer::~FRenderer() {
        Shutdown();
    }

    /**
     * @brief 프로젝트 콘텐츠의 셰이더 경로와 컴파일 캐시 경로를 설정합니다.
     */
    void Renderer::FRenderer::SetProjectPaths(const Asset::FAssetManager& Assets, const std::filesystem::path& CacheDirectory, bool ForwardShading) {
        mMaterialPipelines.clear();
        mShaderInstances.clear();
        mAssets = &Assets;
        mShaderDirectory = Assets.GetEngineShaderRoot();
        mShaderManager.SetCacheDirectory(CacheDirectory);
        mForwardShading = ForwardShading;
    }

    bool Renderer::FRenderer::UsesForwardShading() const {
        return mForwardShading;
    }

    /**
     * @brief Direct3D 11 장치, 스왑 체인과 렌더 파이프라인을 준비합니다.
     */
    bool Renderer::FRenderer::Initialize(void* WindowHandle, Uint32 Width, Uint32 Height) {
        Core::LoadingStatus::BeginStage("Initializing graphics device...", 0.08f);

        if (!InitializeUi(WindowHandle, Width, Height)) {
            Core::ErrorHandler::Fatal("Renderer", "Render pipeline creation failed");
        }

        Core::LoadingStatus::BeginStage("Preparing shaders...", 0.15f);

        if (!CreatePipeline()) {
            MACAW_LOG(LogRenderer, Error, "Cannot initialize the render pipeline using shaders from '{}'.", Core::FilePath::ToGenericUtf8(mShaderDirectory));
            Core::ErrorHandler::Fatal("Renderer", "Render pipeline creation failed");
        }

        Core::LoadingStatus::BeginStage("Building editor meshes...", 0.62f);

        if (!CreateEditorMeshes()) {
            MACAW_LOG(LogRenderer, Error, "Cannot create the editor meshes for the renderer.");
            Core::ErrorHandler::Fatal("Renderer", "Render pipeline creation failed");
        }

        MACAW_LOG(LogRenderer, Log, "{} render pipeline and editor meshes initialized.", mForwardShading ? "Forward" : "Deferred");

        return true;
    }

    /**
     * @brief 장면 파이프라인 없이 창과 스왑체인·장치를 초기화합니다.
     */
    bool Renderer::FRenderer::InitializeUi(void* WindowHandle, Uint32 Width, Uint32 Height) {
        if (mDevice != nullptr || WindowHandle == nullptr || Width == 0 || Height == 0) {
            MACAW_LOG(LogRenderer, Error, "Invalid renderer initialization state (device exists {}, window provided {}, size {}x{}).", mDevice != nullptr, WindowHandle != nullptr, Width, Height);
            Core::ErrorHandler::Fatal("Renderer", "Invalid renderer initialization state");
        }

        Microsoft::WRL::ComPtr<IDXGIFactory1> TearingFactory{};
        Microsoft::WRL::ComPtr<IDXGIFactory5> TearingFactory5{};
        BOOL TearingSupported{FALSE};

        mTearingSupported = SUCCEEDED(CreateDXGIFactory1(IID_PPV_ARGS(TearingFactory.GetAddressOf()))) && SUCCEEDED(TearingFactory.As(&TearingFactory5)) && SUCCEEDED(TearingFactory5->CheckFeatureSupport(DXGI_FEATURE_PRESENT_ALLOW_TEARING, &TearingSupported, sizeof(TearingSupported))) && TearingSupported != FALSE;

        DXGI_SWAP_CHAIN_DESC Description{};
        Description.BufferDesc.Width = Width;
        Description.BufferDesc.Height = Height;
        Description.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        Description.SampleDesc.Count = 1;

        Description.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        Description.BufferCount = 2;

        Description.OutputWindow = static_cast<HWND>(WindowHandle);
        Description.Windowed = true;
        Description.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
        Description.Flags = mTearingSupported ? DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING : 0;

        UINT Flags{D3D11_CREATE_DEVICE_BGRA_SUPPORT};

#ifdef _DEBUG
        Flags |= D3D11_CREATE_DEVICE_DEBUG;
#endif

        const D3D_FEATURE_LEVEL Level{D3D_FEATURE_LEVEL_11_0};
        HRESULT Result{E_FAIL};

        for (Int32 Attempt{}; Attempt < 4 && FAILED(Result); ++Attempt) {
            const D3D_DRIVER_TYPE Driver{Attempt >= 2 ? D3D_DRIVER_TYPE_WARP : D3D_DRIVER_TYPE_HARDWARE};
            const UINT AttemptFlags{(Attempt & 1) != 0 ? Flags & ~D3D11_CREATE_DEVICE_DEBUG : Flags};

            Result = D3D11CreateDeviceAndSwapChain(nullptr, Driver, nullptr, AttemptFlags, &Level, 1, D3D11_SDK_VERSION, &Description, mSwapChain.GetAddressOf(), mDevice.GetAddressOf(), nullptr, mContext.GetAddressOf());

            if (SUCCEEDED(Result)) {
                MACAW_LOG(LogRenderer, Log, "Created Direct3D 11 device and swap chain ({} driver, {}x{}, debug layer {}).", Driver == D3D_DRIVER_TYPE_WARP ? "WARP" : "hardware", Width, Height, (AttemptFlags & D3D11_CREATE_DEVICE_DEBUG) != 0);
            }
        }

        if (FAILED(Result)) {
            MACAW_LOG(LogRenderer, Error, "Cannot create a Direct3D 11 device and swap chain for {}x{} (HRESULT 0x{:08X}).", Width, Height, static_cast<Uint32>(Result));
            Core::ErrorHandler::ReportHRESULT(Result, "Renderer", "D3D11 device creation failed", Core::ErrorHandler::EErrorLevel::Critical);
        }

        Microsoft::WRL::ComPtr<IDXGIFactory> Factory{};

        if (SUCCEEDED(mSwapChain->GetParent(IID_PPV_ARGS(Factory.GetAddressOf())))) {
            Factory->MakeWindowAssociation(Description.OutputWindow, DXGI_MWA_NO_ALT_ENTER);
        }

        return CreateBackBuffer(Width, Height);
    }

    /**
     * @brief 종속 객체를 역순으로 정리하고 여러 번 호출해도 안전한 종료 상태로 만듭니다.
     */
    void Renderer::FRenderer::Shutdown() {
        if (mContext != nullptr) {
            mContext->ClearState();
            mContext->Flush();
        }

        mMeshes = {};
        mEditorMeshes = {};
        mLineVertices = Core::TArray<Renderer::FLineVertex>{};
        mTextRenderer.reset();
        mSpriteRenderer.reset();
        mParticleRenderer.reset();
        mPostProcessResources.reset();
        mSkyResources.reset();
        mGridResources.reset();
        mLandscapeResources.reset();

        mOverlayLayout.Reset();
        mEditorMeshBuffer.Reset();
        mOverlayBlend.Reset();
        mAdditiveBlend.Reset();
        mViewBuffer.Reset();
        mLineViewBuffer.Reset();
        mLineBuffer.Reset();
        mDebugMeshVertices.Reset();
        mDebugMeshIndices.Reset();
        mDebugMeshRasterizer.Reset();
        mMeshInstanceBuffer.Reset();

        mShadowDepthPass.reset();
        mOpaqueMeshPass.reset();
        mTranslucencyMeshPass.reset();
        mDecalPass.reset();
        mDeferredLightingPass.reset();
        mMaterialPipelines.clear();
        mShaderInstances.clear();
        mLightingResources.reset();
        mShadowResources.reset();
        mDefaultMaterial.reset();
        mDefaultMaterialTexture.reset();
        mCheckerboardBackground.Reset();
        mMaterialSampler.Reset();

        mLineVertexShader.Reset();
        mLinePixelShader.Reset();
        mLineLayout.Reset();

        mGizmoVertexShader.Reset();
        mGizmoPixelShader.Reset();
        mDepthClearVertexShader.Reset();
        mShaderManager.Clear();
        mShadersDirty = false;

        mRasterizer.Reset();
        mWireframeRasterizer.Reset();
        mScissorRasterizer.Reset();
        mDepthEnabled.Reset();
        mGBufferDepth.Reset();
        mDepthReadOnly.Reset();
        mDepthDisabled.Reset();
        mDepthAlways.Reset();

        mBackBuffer.reset();
        mSwapChain.Reset();
        mAllowTearing = false;
        mTearingSupported = false;

        if (mContext != nullptr) {
            mContext->Flush();
        }

        mContext.Reset();
        mDevice.Reset();

        mWidth = 0;
        mHeight = 0;
        mStats = {};
    }

    /**
     * @brief 렌더러 장치를 참조하는 새로운 렌더 장면을 생성합니다.
     */
    std::unique_ptr<Engine::FSceneInterface> Renderer::FRenderer::AllocateScene() {
        Core::ErrorHandler::Report(mDevice == nullptr, "Renderer", "Scene allocation requires an initialized device", Core::ErrorHandler::EErrorLevel::Critical);

        return std::make_unique<Renderer::FScene>(mDevice.Get(), mContext.Get());
    }

    /**
     * @brief CPU 메시를 종류별 GPU 정점·인덱스 버퍼에 업로드합니다.
     */
    bool Renderer::FRenderer::UploadMesh(Engine::EPrimitiveType Type, const Asset::FMeshData& Mesh) {
        if (Type >= Engine::EPrimitiveType::Count || mDevice == nullptr) {
            return false;
        }

        auto Resource{CoreUObject::NewObject<Asset::UStaticMesh>()};

        if (!Resource->SetMeshData(Mesh) || !Resource->CreateResources(mDevice.Get())) {
            return false;
        }

        mMeshes[static_cast<Index_t>(Type)] = std::move(Resource);

        return true;
    }

    /**
     * @brief 지정한 픽셀 크기의 오프스크린 렌더 타깃을 생성합니다.
     */
    std::unique_ptr<Engine::FRenderTarget> Renderer::FRenderer::CreateRenderTarget(Uint32 Width, Uint32 Height) {
        auto Target{std::make_unique<Renderer::FDXRenderTarget>(mForwardShading)};

        return mDevice != nullptr && Target->Resize(mDevice.Get(), Width, Height) ? std::move(Target) : nullptr;
    }

    /**
     * @brief 기존 오프스크린 렌더 타깃을 새 픽셀 크기로 변경합니다.
     */
    std::unique_ptr<Asset::UTexture2D> FRenderer::CaptureRenderTarget(const Engine::FRenderTarget& Target, Core::FString& Error) {
        const auto* Native{dynamic_cast<const Renderer::FDXRenderTarget*>(&Target)};

        if (Native == nullptr || Native->GetOutputColor() == nullptr || mContext == nullptr) {
            Error = "Invalid render target capture";

            return nullptr;
        }

        auto Texture{CoreUObject::NewObject<Asset::UTexture2D>()};

        if (!Texture->Configure(Target.GetWidth(), Target.GetHeight(), Asset::ETextureFormat::RGBA8, Asset::ETextureUsage::ShaderResource) || !Texture->CreateResources(mDevice.Get())) {
            Error = "Cannot allocate the captured image";

            return nullptr;
        }

        mContext->OMSetRenderTargets(0, nullptr, nullptr);
        mContext->CopyResource(Texture->GetTexture(), Native->GetOutputColor()->GetTexture());

        return Texture;
    }

    std::unique_ptr<Asset::UTexture2D> FRenderer::CaptureTexture(const Asset::UTexture2D& Source, Uint32 Width, Uint32 Height, const FVector4& Region, Core::FString& Error, bool CheckerboardBackground) {
        if (mContext == nullptr || mPostProcessResources == nullptr || !Source.HasResources() || !std::isfinite(Region.x) || !std::isfinite(Region.y) || !std::isfinite(Region.z) || !std::isfinite(Region.w) || Region.x < 0.0f || Region.y < 0.0f || Region.z <= 0.0f || Region.w <= 0.0f || Region.x + Region.z > static_cast<float>(Width) + 0.01f || Region.y + Region.w > static_cast<float>(Height) + 0.01f) {
            Error = "Invalid texture capture";

            return nullptr;
        }

        auto Texture{CoreUObject::NewObject<Asset::UTexture2D>()};

        if (!Texture->Configure(Width, Height, Asset::ETextureFormat::RGBA8, Asset::ETextureUsage::ShaderResource | Asset::ETextureUsage::RenderTarget) || !Texture->CreateResources(mDevice.Get())) {
            Error = "Cannot allocate the texture capture";

            return nullptr;
        }

        constexpr float ClearColor[]{0.065f, 0.078f, 0.10f, 1.0f};
        const D3D11_VIEWPORT Viewport{Region.x, Region.y, Region.z, Region.w, 0.0f, 1.0f};

        mContext->GSSetShader(nullptr, nullptr, 0);
        mContext->HSSetShader(nullptr, nullptr, 0);
        mContext->DSSetShader(nullptr, nullptr, 0);

        const bool CheckerboardDrawn{CheckerboardBackground && CopyCheckerboardBackground(*Texture)};

        if (!CheckerboardDrawn) {
            mContext->ClearRenderTargetView(Texture->GetRenderTargetView(), ClearColor);
        }

        mContext->RSSetViewports(1, &Viewport);
        mPostProcessResources->RenderTexture(mContext.Get(), Source, *Texture, CheckerboardDrawn ? mOverlayBlend.Get() : nullptr);

        return Texture;
    }

    bool Renderer::FRenderer::ResizeRenderTarget(Engine::FRenderTarget* Target, Uint32 Width, Uint32 Height) {
        auto* Native{dynamic_cast<Renderer::FDXRenderTarget*>(Target)};

        if (Native == nullptr || mDevice == nullptr) {
            Core::ErrorHandler::Fatal("Renderer", "Invalid render target resize state");
        }

        mContext->OMSetRenderTargets(0, nullptr, nullptr);

        ID3D11ShaderResourceView* Empty{};

        mContext->PSSetShaderResources(0, 1, &Empty);

        return Native->Resize(mDevice.Get(), Width, Height);
    }

    /**
     * @brief 백 버퍼 크기를 동기화하고 프레임 렌더링 통계를 초기화합니다.
     */
    void Renderer::FRenderer::BeginFrame(Uint32 Width, Uint32 Height) {
        mStats = {};

        if (mShadowResources != nullptr) {
            mShadowResources->BeginFrame();
        }

        if (Width > 0 && Height > 0 && (mWidth != Width || mHeight != Height)) {
            CreateBackBuffer(Width, Height);
        }
    }

    /**
     * @brief 지정한 장면 뷰를 타깃에 렌더링하고 에디터 보조 선분을 그립니다.
     */
    void Renderer::FRenderer::BeginRenderingViewFamily(const Engine::FSceneViewFamily& RequestedFamily) {
        static Core::FStat RenderTime{"unit", "Render submission CPU (inclusive)", Core::EStatUnit::Milliseconds};
        static Core::FStat Views{"render", "Rendered views"};
        static Core::FStat DrawCalls{"render", "Scene/editor draw calls"};
        static Core::FStat Primitives{"render", "Visible primitives (sum of views)"};
        static Core::FStat Uploads{"render", "Object uploads"};
        static Core::FStat LandscapeComponentDrawn{"render", "Landscape components drawn"};
        static Core::FStat LandsacpeComponentTotal{"render", "Landscape components total"};
        static Core::FStat GpuBytes{"memory", "GPU buffers/target estimate (last view)", Core::EStatUnit::Bytes, Core::EStatMode::Gauge};
        const Core::FScopedStatTimer StatTimer{RenderTime};
        const RenderCore::FRenderStats PreviousStats{mStats};
        Engine::FSceneViewFamily Family{RequestedFamily};
        const bool PhysicsBodies{Family.mViewMode == Engine::EViewMode::PhysicsBodies};

        if (mForwardShading && Engine::RequiresDeferredShading(Family.mViewMode)) {
            Family.mViewMode = Engine::EViewMode::Lit_Phong;
        }

        if (PhysicsBodies) {
            Family.mShowFlags.mPrimitives = false;
            Family.mShowFlags.mSprites = false;
            Family.mShowFlags.mText = false;
            Family.mShowFlags.mLightIcons = false;
            Family.mShowFlags.mFogIcons = false;
            Family.mShowFlags.mSky = false;
            Family.mShowFlags.mFog = false;
            Family.mShowFlags.mDepthOfField = false;
            Family.mShowFlags.mFXAA = false;
            Family.mGridSpacing = 0.0f;
            Family.mBackgroundOverlay = nullptr;
            Family.mCheckerboardBackground = false;
        }

        const auto* Scene{dynamic_cast<const Renderer::FScene*>(Family.mScene)};
        auto* Target{dynamic_cast<Renderer::FDXRenderTarget*>(Family.mTarget)};

        if (Scene == nullptr || Target == nullptr || mContext == nullptr) {
            Core::ErrorHandler::Fatal("Renderer", "Invalid scene view family");
        }

        // 지형 LOD·크랙 방지 마스크를 이 뷰의 카메라로 한 번 정합니다. 그림자 패스와 불투명 패스가 같은 값을 읽습니다.
        Renderer::FLandscapeResources::UpdateLods(*Scene, Family.mView, mLandscapeLodSettings, Family.mShowFlags.mLandscapeStitching);

        ID3D11ShaderResourceView* Empty{};

        mContext->PSSetShaderResources(0, 1, &Empty);

        mContext->GSSetShader(nullptr, nullptr, 0);
        mContext->HSSetShader(nullptr, nullptr, 0);
        mContext->DSSetShader(nullptr, nullptr, 0);

        if (!PhysicsBodies && mShadowResources != nullptr) {
            if (!mShadowResources->Prepare(mDevice.Get(), mContext.Get(), *Scene, Family, mShadowSettings, mStats)) {
                Core::ErrorHandler::Report("Shadow", "Shadow atlas preparation failed", Core::ErrorHandler::EErrorLevel::Error);
            }

            DrawShadowDepths(*Scene, Family);
            mShadowResources->Finish(mContext.Get(), Family);
            mShadowResources->Bind(mContext.Get());
        }

        constexpr float ClearColor[]{0.065f, 0.078f, 0.10f, 1.0f};
        const Renderer::FPassTarget SceneTarget{Target->GetSceneColor()->GetRenderTargetView(), Target->GetDepthView(), {0.0f, 0.0f, static_cast<float>(Target->GetWidth()), static_cast<float>(Target->GetHeight()), 0.0f, 1.0f}};
        Renderer::FMeshPassParameters OpaqueParameters{};
        OpaqueParameters.mTarget = SceneTarget;
        OpaqueParameters.mColorAttachments = {&SceneTarget.mColor, 1};
        OpaqueParameters.mViewProjection = Family.mView.mViewProjection;
        Core::TStaticArray<ID3D11RenderTargetView*, Renderer::GBuffer::AttachmentCount> Attachments{};

        if (!mForwardShading) {
            for (Index_t Index{}; Index < Attachments.size(); ++Index) {
                Attachments[Index] = Target->GetGBuffer()[Index]->GetRenderTargetView();
            }

            OpaqueParameters.mColorAttachments = Attachments;
        }

        const bool CheckerboardDrawn{Family.mCheckerboardBackground && CopyCheckerboardBackground(*Target->GetSceneColor())};
        ClearTarget(SceneTarget, CheckerboardDrawn ? nullptr : ClearColor);
        const bool Visualization{Engine::IsBufferVisualization(Family.mViewMode)};
        const bool DepthVisualization{Family.mViewMode == Engine::EViewMode::SceneDepth || Family.mViewMode == Engine::EViewMode::DepthOfFieldWeights};
        const bool ShowDecals{!Visualization || Family.mViewMode == Engine::EViewMode::WorldNormal || Family.mViewMode == Engine::EViewMode::BaseColor || Family.mViewMode == Engine::EViewMode::BaseColorAlpha};
        const bool DrawDecals{!mForwardShading && Family.mShowFlags.mPrimitives && !Scene->GetDecals().empty() && ShowDecals && Family.mViewMode != Engine::EViewMode::Wireframe};
        const bool MarkDecalReceivers{DrawDecals || Family.mViewMode == Engine::EViewMode::SceneStencil};
        const bool NeedsLighting{Family.mViewMode != Engine::EViewMode::Unlit && Family.mViewMode != Engine::EViewMode::WorldNormal};

        if (PhysicsBodies) {
            mContext->RSSetViewports(1, &SceneTarget.mViewport);
            mViewBuffer.Update(mContext.Get(), Family.mView.mViewProjection);
        } else if ((!NeedsLighting || PrepareLighting(Family)) && DrawMeshPass(*mOpaqueMeshPass, *Scene, Family, OpaqueParameters, MarkDecalReceivers)) {
            if (DrawDecals) {
                mStats.mDrawCalls += mDecalPass->Render(mDevice.Get(), mContext.Get(), *Target, Family, Scene->GetDecals());
            }

            if (mDeferredLightingPass != nullptr && !DepthVisualization) {
                mStats.mDrawCalls += mDeferredLightingPass->Render(mContext.Get(), *Target, SceneTarget, Family, mRasterizer.Get());
            }
        }

        mContext->OMSetRenderTargets(1, &SceneTarget.mColor, SceneTarget.mDepth);

        if (Family.mShowFlags.mSky && !Family.mView.mOrthographic && Family.mViewMode != Engine::EViewMode::Wireframe && !Visualization) {
            mStats.mDrawCalls += mSkyResources->Render(mDevice.Get(), mContext.Get(), SceneTarget, Family.mView, *Scene, Family.mPreviewSky);
        }

        // 지형 디버그 오버레이(A4): 조명이 끝난 장면 색 위에, 깊이는 읽기만 하며 LOD 색·와이어프레임을 덧그립니다.
        if (!PhysicsBodies && (Family.mShowFlags.mLandscapeLODColoration || Family.mShowFlags.mLandscapeWireframe)) {
            mContext->OMSetRenderTargets(1, &SceneTarget.mColor, SceneTarget.mDepth);
            mContext->RSSetViewports(1, &SceneTarget.mViewport);
            mViewBuffer.Update(mContext.Get(), Family.mView.mViewProjection);
            mViewBuffer.Bind(mContext.Get(), RenderCore::EShaderStage::Vertex, 1);
            mStats.mDrawCalls += mLandscapeResources->RenderDebug(mContext.Get(), *Scene, Family);

            // 뒤에 오는 그리드·반투명 패스가 기대하는 기본 상태로 되돌립니다.
            mContext->RSSetState(mRasterizer.Get());
            mContext->OMSetBlendState(nullptr, nullptr, 0xFFFFFFFF);
            mContext->OMSetDepthStencilState(nullptr, 0);
        }

        // 그리드는 반투명 패스보다 먼저 그립니다. 깊이 기반 시각화에서는 후처리가 색상을 덮어쓰므로 그 뒤에 그립니다.
        const bool DrawGrid{Family.mGridSpacing > 0.0f};

        if (DrawGrid && !DepthVisualization) {
            mStats.mDrawCalls += mGridResources->Render(mContext.Get(), SceneTarget, Family.mView, Family.mGridSpacing);
        }

        ID3D11RenderTargetView* RenderTarget{};

        const FVector4 LineView{Family.mView.mSize.x, Family.mView.mSize.y, 1.0f / std::max(Family.mView.mSize.x, 1.0f), 1.0f / std::max(Family.mView.mSize.y, 1.0f)};

        mLineViewBuffer.Update(mContext.Get(), LineView);

        const Renderer::FTranslucencyMeshPass::FRenderParameters TranslucencyParameters{mSpriteRenderer.get(), mTextRenderer.get(), mParticleRenderer.get(), mOverlayBlend.Get(), mDepthReadOnly.Get(), mDepthDisabled.Get(), mRasterizer.Get(), mWireframeRasterizer.Get()};

        if (!Visualization) {
            const auto Translucency{mTranslucencyMeshPass->Render(Family, false, TranslucencyParameters)};
            mStats.mDrawCalls += Translucency.mDrawCalls;
            mStats.mVisiblePrimitives += Translucency.mVisiblePrimitives;
        }

        FinishLighting();
        mStats.mDrawCalls += mPostProcessResources->Render(mContext.Get(), *Target, Family, Scene->GetHeightFogs());
        RenderTarget = Target->GetRenderTargetView();

        if (DrawGrid && DepthVisualization) {
            Renderer::FPassTarget OutputTarget{SceneTarget};
            OutputTarget.mColor = RenderTarget;
            mStats.mDrawCalls += mGridResources->Render(mContext.Get(), OutputTarget, Family.mView, Family.mGridSpacing);
        }

        mContext->OMSetRenderTargets(1, &RenderTarget, Target->GetDepthView());

        const auto Editor{mTranslucencyMeshPass->Render(Family, true, TranslucencyParameters)};
        mStats.mDrawCalls += Editor.mDrawCalls;
        mStats.mVisiblePrimitives += Editor.mVisiblePrimitives;

        if (Family.mEditorElements != nullptr) {
            DrawMeshes(Family.mEditorElements, true);
            DrawLines(Family.mEditorElements, true);
        }

        if (Family.mBackgroundOverlay != nullptr) {
            mContext->ClearDepthStencilView(Target->GetDepthView(), D3D11_CLEAR_DEPTH, 1.0f, 0);
            DrawMeshes(Family.mBackgroundOverlay, false);
            DrawLines(Family.mBackgroundOverlay, false);
        }

        if (Family.mEditorElements != nullptr) {
            mContext->ClearDepthStencilView(Target->GetDepthView(), D3D11_CLEAR_DEPTH, 1.0f, 0);
            DrawMeshes(Family.mEditorElements, false);
            DrawLines(Family.mEditorElements, false);
        }

        mStats.mDrawCalls += mTranslucencyMeshPass->RenderOverlayTexts(Family, TranslucencyParameters);

        mStats.mGpuBytes = Scene->GetPrimitiveCount() * sizeof(Renderer::FObjectConstants) + sizeof(FMatrix) + sizeof(Renderer::FEditorMeshConstants) + mLineBuffer.GetResourceBytes() + Target->GetResourceBytes();
        mStats.mGpuBytes += mTextRenderer != nullptr ? mTextRenderer->GetResourceBytes() : 0;
        mStats.mGpuBytes += mSpriteRenderer != nullptr ? mSpriteRenderer->GetResourceBytes() : 0;
        mStats.mGpuBytes += mDebugMeshVertices.GetResourceBytes() + mDebugMeshIndices.GetResourceBytes();
        mStats.mGpuBytes += mParticleRenderer != nullptr ? mParticleRenderer->GetResourceBytes() : 0;
        mStats.mGpuBytes += mStats.mShadowAtlasBytes;
        mStats.mGpuBytes += mMeshInstanceBuffer.GetResourceBytes();

        for (const auto& Mesh : mMeshes) {
            mStats.mGpuBytes += Mesh != nullptr ? Mesh->GetResourceBytes() : 0;
        }

        for (const auto& Mesh : mEditorMeshes) {
            mStats.mGpuBytes += Mesh != nullptr ? Mesh->GetResourceBytes() : 0;
        }

        mContext->OMSetRenderTargets(0, nullptr, nullptr);
        Views.Add();
        DrawCalls.Add(mStats.mDrawCalls - PreviousStats.mDrawCalls);
        Primitives.Add(mStats.mVisiblePrimitives - PreviousStats.mVisiblePrimitives);
        Uploads.Add(mStats.mTransformUpdates - PreviousStats.mTransformUpdates);
        GpuBytes.Set(static_cast<double>(mStats.mGpuBytes));
        Renderer::RendererStats::ShadowMaps.Add(mStats.mShadowMaps);
        Renderer::RendererStats::ShadowDrawCalls.Add(mStats.mShadowDrawCalls);
        Renderer::RendererStats::ShadowReducedLights.Add(mStats.mShadowReducedLights);
        Renderer::RendererStats::ShadowDroppedLights.Add(mStats.mShadowDroppedLights);
        Renderer::RendererStats::ShadowSkippedLights.Add(mStats.mShadowSkippedLights);
        Renderer::RendererStats::ShadowCachedTiles.Add(mStats.mShadowCachedTiles);
        Renderer::RendererStats::ShadowAtlasBytes.Set(static_cast<double>(mStats.mShadowAtlasBytes));
        Renderer::RendererStats::ShadowAllocatedBytes.Set(static_cast<double>(mStats.mShadowAllocatedBytes));
        Renderer::RendererStats::DirectionalLights.Add(mStats.mDirectionalLights);
        Renderer::RendererStats::PointLights.Add(mStats.mPointLights);
        Renderer::RendererStats::SpotLights.Add(mStats.mSpotLights);
    }

    /**
     * @brief UI 렌더링에 사용할 백 버퍼와 뷰포트를 설정합니다.
     */
    void Renderer::FRenderer::BeginUiRender() {
        if (mShadowResources != nullptr) {
            mShadowResources->UpdatePreview(mContext.Get());
        }

        if (mBackBuffer != nullptr && mBackBuffer->HasResources()) {
            ID3D11RenderTargetView* Target{mBackBuffer->GetRenderTargetView()};

            mContext->OMSetRenderTargets(1, &Target, nullptr);

            constexpr float Clear[]{0.045f, 0.05f, 0.065f, 1.0f};

            mContext->ClearRenderTargetView(Target, Clear);
        }
    }

    /**
     * @brief 스왑 체인의 백 버퍼를 화면에 표시합니다.
     */
    void Renderer::FRenderer::Present() {
        PresentFrame();
    }

    bool Renderer::FRenderer::PresentFrame() {
        static Core::FStat PresentTime{"unit", "Present / VSync CPU", Core::EStatUnit::Milliseconds};
        const Core::FScopedStatTimer StatTimer{PresentTime};

        if (mSwapChain == nullptr) {
            return false;
        }

        BOOL Fullscreen{FALSE};
        const bool AllowTearing{mAllowTearing && mTearingSupported && SUCCEEDED(mSwapChain->GetFullscreenState(&Fullscreen, nullptr)) && Fullscreen == FALSE};
        const UINT SyncInterval{AllowTearing ? 0u : 1u};
        const UINT Flags{AllowTearing ? DXGI_PRESENT_ALLOW_TEARING : 0u};

        const HRESULT Result{mSwapChain->Present(SyncInterval, Flags)};

        if (FAILED(Result)) {
            Core::ErrorHandler::Fatal("Renderer", "Presentation failed");
        }

        return Result == S_OK;
    }

    /**
     * @brief 렌더 타깃의 최종 컬러를 스왑 체인 백 버퍼에 복사합니다.
     */
    bool Renderer::FRenderer::CopyToBackBuffer(Engine::FRenderTarget* Target) {
        const auto* Native{dynamic_cast<Renderer::FDXRenderTarget*>(Target)};

        if (Native == nullptr || Native->GetOutputColor() == nullptr || mBackBuffer == nullptr || Native->GetWidth() != mWidth || Native->GetHeight() != mHeight) {
            return false;
        }

        ID3D11ShaderResourceView* Empty{};

        mContext->PSSetShaderResources(0, 1, &Empty);
        mContext->OMSetRenderTargets(0, nullptr, nullptr);
        mContext->CopyResource(mBackBuffer->GetTexture(), Native->GetOutputColor()->GetTexture());

        return true;
    }

    /**
     * @brief 비동기 프레젠테이션의 화면 찢김 허용 설정을 변경합니다.
     */
    bool Renderer::FRenderer::SetAllowTearing(bool Allow) {
        if (mSwapChain == nullptr || (Allow && !mTearingSupported)) {
            return false;
        }

        mAllowTearing = Allow;

        return true;
    }

    /**
     * @brief 화면 찢김을 허용하도록 설정했는지 반환합니다.
     */
    bool Renderer::FRenderer::IsTearingAllowed() const {
        return mAllowTearing;
    }

    /**
     * @brief 현재 DXGI 환경이 화면 찢김 허용을 지원하는지 반환합니다.
     */
    bool Renderer::FRenderer::IsTearingSupported() const {
        return mTearingSupported;
    }

    /**
     * @brief Direct3D 11 장치의 비소유 주소를 반환합니다.
     */
    void* Renderer::FRenderer::GetNativeDevice() const {
        return mDevice.Get();
    }

    /**
     * @brief Direct3D 11 즉시 컨텍스트의 비소유 주소를 반환합니다.
     */
    void* Renderer::FRenderer::GetNativeContext() const {
        return mContext.Get();
    }

    /**
     * @brief 프레임 렌더링 통계를 반환합니다.
     */
    RenderCore::FRenderStats Renderer::FRenderer::GetStats() const {
        return mStats;
    }

    /**
     * @brief 현재 그림자 아틀라스의 검사 정보를 반환합니다.
     */
    RenderCore::FShadowAtlasView Renderer::FRenderer::GetShadowAtlasView() const {
        return mShadowResources != nullptr ? mShadowResources->GetView() : RenderCore::FShadowAtlasView{};
    }

    /**
     * @brief 콘솔에서 조절하는 그림자 렌더링 옵션을 반환합니다.
     */
    RenderCore::FShadowSettings Renderer::FRenderer::GetShadowSettings() const {
        return mShadowSettings;
    }

    /**
     * @brief 콘솔에서 조절하는 그림자 렌더링 옵션을 변경합니다.
     */
    void Renderer::FRenderer::SetShadowSettings(const RenderCore::FShadowSettings& Settings) {
        mShadowSettings = Settings;
    }

    /**
     * @brief 콘솔에서 조절하는 지형 LOD 문턱값을 반환합니다.
     */
    RenderCore::FLandscapeLodSettings Renderer::FRenderer::GetLandscapeLodSettings() const {
        return mLandscapeLodSettings;
    }

    /**
     * @brief 콘솔에서 조절하는 지형 LOD 문턱값을 변경합니다.
     */
    void Renderer::FRenderer::SetLandscapeLodSettings(const RenderCore::FLandscapeLodSettings& Settings) {
        mLandscapeLodSettings = Settings;
    }

    /**
     * @brief 변경된 셰이더를 다시 컴파일하고 필요한 GPU 셰이더를 갱신합니다.
     */
    bool Renderer::FRenderer::ReloadChangedShaders() {
        return ReloadShaders(false);
    }

    bool Renderer::FRenderer::ReloadAllShaders() {
        return ReloadShaders(true);
    }

    bool Renderer::FRenderer::ReloadShaders(bool ForceCompile) {
        if (mDevice == nullptr) {
            return false;
        }

        Core::TArray<CoreUObject::TObjectRef<RenderCore::UShader>> ChangedShaders{};
        Core::FString Diagnostics{};
        const bool Success{ForceCompile ? mShaderManager.ReloadAll(ChangedShaders, Diagnostics) : mShaderManager.ReloadChanged(ChangedShaders, Diagnostics)};

        mShadersDirty = mShadersDirty || !ChangedShaders.empty();

        if (!Diagnostics.empty()) {
            Core::ErrorHandler::Report("Shader", Diagnostics, Core::ErrorHandler::EErrorLevel::Warning);
        }

        bool PipelinesReady{true};

        if (Success) {
            for (auto Iterator{mMaterialPipelines.begin()}; Iterator != mMaterialPipelines.end();) {
                if (Iterator->second == nullptr || !Iterator->second->HasResources()) {
                    Iterator = mMaterialPipelines.erase(Iterator);

                    continue;
                }

                Core::FString Error{};

                if (!Iterator->second->IsCurrent() && !Iterator->second->CreateResources(mDevice.Get(), Error)) {
                    Core::ErrorHandler::Report("Material", Error, Core::ErrorHandler::EErrorLevel::Warning);

                    PipelinesReady = false;
                }

                ++Iterator;
            }
        }

        return Success && (!mShadersDirty || CreateShaders()) && PipelinesReady;
    }

    Core::TArray<RenderCore::FShaderDescription> Renderer::FRenderer::GetShaderValidationTargets(const std::filesystem::path& Path) const {
        return mShaderManager.GetSourceVariants(Path);
    }

    /**
     * @brief 폰트 메트릭으로 텍스트의 로컬 평면 경계를 계산합니다.
     */
    bool Renderer::FRenderer::GetTextBounds(const Core::FString& Text, FVector2& Minimum, FVector2& Maximum) const {
        return mTextRenderer != nullptr && mTextRenderer->GetBounds(Text, Minimum, Maximum);
    }

    /**
     * @brief 프로젝트 HLSL 소스를 지정한 진입점과 프로파일로 컴파일합니다.
     */
    bool Renderer::FRenderer::Compile(const std::filesystem::path& Source, const char* Entry, const char* Target, CoreUObject::TObjectRef<RenderCore::UShader>& Code) {
        RenderCore::FShaderDescription Description{};
        Description.mSourcePath = mShaderDirectory / Source;
        Description.mIncludeDirectories = {mShaderDirectory};
        Description.mEntryPoint = Entry;
        Description.mTargetProfile = Target;

#ifdef _DEBUG
        Description.mCompileFlags |= D3DCOMPILE_DEBUG | D3DCOMPILE_SKIP_OPTIMIZATION;
#else
        Description.mCompileFlags |= D3DCOMPILE_OPTIMIZATION_LEVEL3;
#endif

        Core::LoadingStatus::ReportFile("Loading", Description.mSourcePath);

        Core::FString Diagnostics{};

        Code = mShaderManager.Load(Description, Diagnostics);

        if (!Diagnostics.empty()) {
            Core::ErrorHandler::Report("Shader", Diagnostics, Code != nullptr ? Core::ErrorHandler::EErrorLevel::Warning : Core::ErrorHandler::EErrorLevel::Error);
        }

        return Code != nullptr;
    }

    /**
     * @brief 장면 렌더링에 사용할 셰이더와 입력 레이아웃을 생성합니다.
     */
    bool Renderer::FRenderer::CreateShaders() {
        CoreUObject::TObjectRef<RenderCore::UShader> VertexCode{};
        CoreUObject::TObjectRef<RenderCore::UShader> PixelCode{};
        CoreUObject::TObjectRef<RenderCore::UShader> ComputeCode{};
        Microsoft::WRL::ComPtr<ID3D11VertexShader> LineVertex{};
        Microsoft::WRL::ComPtr<ID3D11PixelShader> LinePixel{};
        Microsoft::WRL::ComPtr<ID3D11InputLayout> LineLayout{};
        Microsoft::WRL::ComPtr<ID3D11VertexShader> GizmoVertex{};
        Microsoft::WRL::ComPtr<ID3D11PixelShader> GizmoPixel{};
        Microsoft::WRL::ComPtr<ID3D11InputLayout> OverlayLayout{};

        if (!Compile(LineShader, "VertexMain", "vs_5_0", VertexCode) || !Compile(LineShader, "PixelMain", "ps_5_0", PixelCode)) {
            return false;
        }

        const Core::TStaticArray<D3D11_INPUT_ELEMENT_DESC, 3> LineElements{{{"START", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, offsetof(Renderer::FLineVertex, mStartAndWidth), D3D11_INPUT_PER_INSTANCE_DATA, 1}, {"END", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, offsetof(Renderer::FLineVertex, mEnd), D3D11_INPUT_PER_INSTANCE_DATA, 1}, {"COLOR", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, offsetof(Renderer::FLineVertex, mColor), D3D11_INPUT_PER_INSTANCE_DATA, 1}}};

        if (FAILED(mDevice->CreateVertexShader(VertexCode->GetByteCode().data(), VertexCode->GetByteCode().size(), nullptr, LineVertex.GetAddressOf())) || FAILED(mDevice->CreatePixelShader(PixelCode->GetByteCode().data(), PixelCode->GetByteCode().size(), nullptr, LinePixel.GetAddressOf())) || FAILED(mDevice->CreateInputLayout(LineElements.data(), static_cast<UINT>(LineElements.size()), VertexCode->GetByteCode().data(), VertexCode->GetByteCode().size(), LineLayout.GetAddressOf()))) {
            Core::ErrorHandler::Report("Renderer", "Line pipeline allocation failed", Core::ErrorHandler::EErrorLevel::Error);

            return false;
        }

        VertexCode.Reset();
        PixelCode.Reset();

        if (!Compile(GizmoShader, "VertexMain", "vs_5_0", VertexCode) || !Compile(GizmoShader, "PixelMain", "ps_5_0", PixelCode)) {
            return false;
        }

        const Core::TStaticArray<D3D11_INPUT_ELEMENT_DESC, 1> OverlayElements{{{"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0}}};

        if (FAILED(mDevice->CreateVertexShader(VertexCode->GetByteCode().data(), VertexCode->GetByteCode().size(), nullptr, GizmoVertex.GetAddressOf())) || FAILED(mDevice->CreatePixelShader(PixelCode->GetByteCode().data(), PixelCode->GetByteCode().size(), nullptr, GizmoPixel.GetAddressOf())) || FAILED(mDevice->CreateInputLayout(OverlayElements.data(), static_cast<UINT>(OverlayElements.size()), VertexCode->GetByteCode().data(), VertexCode->GetByteCode().size(), OverlayLayout.GetAddressOf()))) {
            Core::ErrorHandler::Report("Renderer", "Gizmo pipeline allocation failed", Core::ErrorHandler::EErrorLevel::Error);

            return false;
        }

        if (!Compile("Text.hlsl", "VertexMain", "vs_5_0", VertexCode) || !Compile("Text.hlsl", "PixelMain", "ps_5_0", PixelCode) || !mTextRenderer->CreateShaders(mDevice.Get(), VertexCode->GetByteCode(), PixelCode->GetByteCode())) {
            return false;
        }

        if (!Compile("Sprite.hlsl", "VertexMain", "vs_5_0", VertexCode) || !Compile("Sprite.hlsl", "PixelMain", "ps_5_0", PixelCode) || !mSpriteRenderer->CreateShaders(mDevice.Get(), VertexCode->GetByteCode(), PixelCode->GetByteCode())) {
            return false;
        }

        std::error_code ParticleShaderError{};
        const auto SpriteSource{mShaderDirectory / "ParticleSprite.hlsl"};
        const auto TrailSource{mShaderDirectory / "ParticleTrail.hlsl"};

        if (std::filesystem::is_regular_file(SpriteSource, ParticleShaderError)) {
            if (!Compile(SpriteSource, "VertexMain", "vs_5_0", VertexCode) || !Compile(SpriteSource, "PixelMain", "ps_5_0", PixelCode) || !mParticleRenderer->CreateShaders(mDevice.Get(), VertexCode->GetByteCode(), PixelCode->GetByteCode())) {
                return false;
            }
        } else {
            Core::ErrorHandler::Report("Renderer", "ParticleSprite.hlsl is missing; sprite particles are not drawn", Core::ErrorHandler::EErrorLevel::Warning);
        }

        if (std::filesystem::is_regular_file(TrailSource, ParticleShaderError)) {
            if (!Compile(TrailSource, "VertexMain", "vs_5_0", VertexCode) || !Compile(TrailSource, "PixelMain", "ps_5_0", PixelCode) || !mParticleRenderer->CreateTrailShaders(mDevice.Get(), VertexCode->GetByteCode(), PixelCode->GetByteCode())) {
                return false;
            }
        } else {
            Core::ErrorHandler::Report("Renderer", "ParticleTrail.hlsl is missing; beam and ribbon particles are not drawn", Core::ErrorHandler::EErrorLevel::Warning);
        }

        if (!Compile("PostProcess.hlsl", "VertexMain", "vs_5_0", VertexCode) || !Compile("PostProcess.hlsl", "PixelMain", "ps_5_0", PixelCode) || !mPostProcessResources->CreateShaders(mDevice.Get(), VertexCode->GetByteCode(), PixelCode->GetByteCode())) {
            return false;
        }

        // DOF 셰이더를 갖고 있지 않은 기존 프로젝트도 기존 후처리로 열 수 있습니다.
        std::error_code ShaderFileError{};
        if (std::filesystem::is_regular_file(mShaderDirectory / "DepthOfField.hlsl", ShaderFileError)) {
            CoreUObject::TObjectRef<RenderCore::UShader> SeparateCode{};
            CoreUObject::TObjectRef<RenderCore::UShader> BlurCode{};
            CoreUObject::TObjectRef<RenderCore::UShader> CompositeCode{};

            if (!Compile("DepthOfField.hlsl", "SeparateDepthOfField", "ps_5_0", SeparateCode) ||
                !Compile("DepthOfField.hlsl", "BlurDepthOfField", "ps_5_0", BlurCode) ||
                !Compile("DepthOfField.hlsl", "CompositeDepthOfField", "ps_5_0", CompositeCode) ||
                !mPostProcessResources->CreateDepthOfFieldShaders(mDevice.Get(), SeparateCode->GetByteCode(), BlurCode->GetByteCode(), CompositeCode->GetByteCode())) {
                return false;
            }
        }

        if (mDecalPass != nullptr && (!Compile("Decal.hlsl", "VertexMain", "vs_5_0", VertexCode) || !Compile("Decal.hlsl", "PixelMain", "ps_5_0", PixelCode) || !mDecalPass->CreateShaders(mDevice.Get(), VertexCode->GetByteCode(), PixelCode->GetByteCode()))) {
            return false;
        }

        if (mDeferredLightingPass != nullptr && (!Compile("DeferredLighting.hlsl", "VertexMain", "vs_5_0", VertexCode) || !Compile("DeferredLighting.hlsl", "PixelMain", "ps_5_0", PixelCode) || !mDeferredLightingPass->CreateShaders(mDevice.Get(), VertexCode->GetByteCode(), PixelCode->GetByteCode()))) {
            return false;
        }

        if (!Compile("Sky.hlsl", "VertexMain", "vs_5_0", VertexCode) || !Compile("Sky.hlsl", "PixelMain", "ps_5_0", PixelCode) || !mSkyResources->CreateShaders(mDevice.Get(), VertexCode->GetByteCode(), PixelCode->GetByteCode())) {
            return false;
        }

        if (!Compile("SkyAtmosphere.hlsl", "PixelMainAtmosphere", "ps_5_0", PixelCode) || !mSkyResources->CreateAtmosphereShader(mDevice.Get(), PixelCode->GetByteCode())) {
            return false;
        }

        if (!Compile("Grid.hlsl", "VertexMain", "vs_5_0", VertexCode) || !Compile("Grid.hlsl", "PixelMain", "ps_5_0", PixelCode) || !mGridResources->CreateShaders(mDevice.Get(), VertexCode->GetByteCode(), PixelCode->GetByteCode())) {
            return false;
        }

        if (!Compile("LandscapeDebug.hlsl", "VertexMain", "vs_5_0", VertexCode) || !Compile("LandscapeDebug.hlsl", "PixelMain", "ps_5_0", PixelCode) || !mLandscapeResources->CreateShaders(mDevice.Get(), VertexCode->GetByteCode(), PixelCode->GetByteCode())) {
            return false;
        }

        if (!Compile("TileLightCulling.hlsl", "ComputeMain", "cs_5_0", ComputeCode) || !mLightingResources->CreateShaders(mDevice.Get(), ComputeCode->GetByteCode())) {
            return false;
        }

        Microsoft::WRL::ComPtr<ID3D11VertexShader> DepthClearVertex{};

        if (!Compile("Depth.hlsl", "ClearMain", "vs_5_0", VertexCode) || FAILED(mDevice->CreateVertexShader(VertexCode->GetByteCode().data(), VertexCode->GetByteCode().size(), nullptr, DepthClearVertex.GetAddressOf()))) {
            Core::ErrorHandler::Report("Renderer", "Depth clear shader allocation failed", Core::ErrorHandler::EErrorLevel::Error);

            return false;
        }

        mDepthClearVertexShader = std::move(DepthClearVertex);
        mLineVertexShader = std::move(LineVertex);
        mLinePixelShader = std::move(LinePixel);
        mLineLayout = std::move(LineLayout);
        mGizmoVertexShader = std::move(GizmoVertex);
        mGizmoPixelShader = std::move(GizmoPixel);
        mOverlayLayout = std::move(OverlayLayout);
        mShadersDirty = false;

        return true;
    }

    /**
     * @brief 스왑 체인을 조정하고 백 버퍼 렌더 타깃 뷰를 생성합니다.
     */
    bool Renderer::FRenderer::CreateBackBuffer(Uint32 Width, Uint32 Height) {
        mContext->OMSetRenderTargets(0, nullptr, nullptr);
        mBackBuffer.reset();

        const UINT Flags{mTearingSupported ? DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING : 0u};

        const HRESULT Result{mSwapChain->ResizeBuffers(0, Width, Height, DXGI_FORMAT_UNKNOWN, Flags)};

        if (FAILED(Result)) {
            MACAW_LOG(LogRenderer, Error, "Cannot resize the swap chain to {}x{} (HRESULT 0x{:08X}).", Width, Height, static_cast<Uint32>(Result));
            Core::ErrorHandler::Fatal("Renderer", "Swap chain resize failed");
        }

        Microsoft::WRL::ComPtr<ID3D11Texture2D> Texture{};
        auto BackBuffer{CoreUObject::NewObject<Asset::UTexture2D>()};

        if (FAILED(mSwapChain->GetBuffer(0, IID_PPV_ARGS(Texture.GetAddressOf()))) || !BackBuffer->AttachResource(Texture.Get(), Asset::ETextureUsage::RenderTarget)) {
            MACAW_LOG(LogRenderer, Error, "Cannot acquire a {}x{} back buffer.", Width, Height);
            Core::ErrorHandler::Fatal("Renderer", "Back buffer allocation failed");
        }

        mBackBuffer = std::move(BackBuffer);
        mWidth = Width;
        mHeight = Height;

        return true;
    }

    /**
     * @brief 메시·선분·기즈모 셰이더, 입력 레이아웃과 고정 파이프라인 상태를 생성합니다.
     */
    bool Renderer::FRenderer::CreatePipeline() {
        mLightingResources = std::make_unique<Renderer::FLightingResources>();
        mShadowResources = std::make_unique<Renderer::FShadowResources>();
        mShadowDepthPass = std::make_unique<Renderer::FShadowDepthPass>(*this, mDevice.Get(), mContext.Get(), mMeshes);
        mOpaqueMeshPass = std::make_unique<Renderer::FOpaqueMeshPass>(*this, mDevice.Get(), mContext.Get(), mMeshes);
        mTranslucencyMeshPass = std::make_unique<Renderer::FTranslucencyMeshPass>(*this, mDevice.Get(), mContext.Get(), mMeshes);
        mTextRenderer = std::make_unique<Renderer::FTextRenderer>();
        mSpriteRenderer = std::make_unique<Renderer::FSpriteRenderer>();
        mParticleRenderer = std::make_unique<Renderer::FParticleRenderer>();
        mPostProcessResources = std::make_unique<Renderer::FPostProcessResources>();
        mSkyResources = std::make_unique<Renderer::FSkyResources>();
        mGridResources = std::make_unique<Renderer::FGridResources>();
        mLandscapeResources = std::make_unique<Renderer::FLandscapeResources>();

        if (!mShadowDepthPass->Initialize()) {
            return false;
        }

        D3D11_BLEND_DESC Blend{};
        Blend.RenderTarget[0] = {true, D3D11_BLEND_SRC_ALPHA, D3D11_BLEND_INV_SRC_ALPHA, D3D11_BLEND_OP_ADD, D3D11_BLEND_ONE, D3D11_BLEND_INV_SRC_ALPHA, D3D11_BLEND_OP_ADD, D3D11_COLOR_WRITE_ENABLE_ALL};

        if (FAILED(mDevice->CreateBlendState(&Blend, mOverlayBlend.GetAddressOf()))) {
            return false;
        }

        D3D11_BLEND_DESC AdditiveBlend{Blend};
        AdditiveBlend.RenderTarget[0].DestBlend = D3D11_BLEND_ONE;

        if (FAILED(mDevice->CreateBlendState(&AdditiveBlend, mAdditiveBlend.GetAddressOf()))) {
            return false;
        }

        if (!mPostProcessResources->Initialize(mDevice.Get())) {
            return false;
        }

        if (!mForwardShading) {
            mDecalPass = std::make_unique<Renderer::FDecalPass>();
            mDeferredLightingPass = std::make_unique<Renderer::FDeferredLightingPass>();

            if (!mDecalPass->Initialize(mDevice.Get(), Blend) || !mDeferredLightingPass->Initialize(mDevice.Get())) {
                return false;
            }
        }

        if (!mGridResources->Initialize(mDevice.Get())) {
            return false;
        }

        if (!mLandscapeResources->Initialize(mDevice.Get())) {
            return false;
        }

        const auto& EngineContent{mAssets->GetEngineContentRoot()};

        if (!mSkyResources->Initialize(mDevice.Get(), EngineContent / "Sky/Epic_BlueSunset_EquiRect_flat.dds.masset", EngineContent / "Sky/PreviewCourtyard.dds.masset")) {
            return false;
        }

        if (!mSpriteRenderer->Initialize(mDevice.Get()) || !mParticleRenderer->Initialize(mDevice.Get())) {
            return false;
        }

        if (!mTextRenderer->Initialize(mDevice.Get(), EngineContent / "Fonts/Default.json")) {
            return false;
        }

        if (!CreateShaders()) {
            return false;
        }

        mDefaultMaterial = CoreUObject::NewObject<Asset::UMaterial>();
        mDefaultMaterial->SetShader(RenderCore::UShader::GetDefault());
        mDefaultMaterialTexture = CoreUObject::NewObject<Asset::UTexture2D>();

        if (!mDefaultMaterialTexture->SetPixels(1, 1, Asset::ETextureFormat::RGBA8, Core::TArray<Uint8>{255, 255, 255, 255}) || !mDefaultMaterialTexture->CreateResources(mDevice.Get()) || GetMaterialPipeline(*mDefaultMaterial) == nullptr) {
            return false;
        }

        D3D11_SAMPLER_DESC Sampler{};
        Sampler.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        Sampler.AddressU = D3D11_TEXTURE_ADDRESS_WRAP;
        Sampler.AddressV = D3D11_TEXTURE_ADDRESS_WRAP;
        Sampler.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
        Sampler.MaxLOD = D3D11_FLOAT32_MAX;

        if (FAILED(mDevice->CreateSamplerState(&Sampler, mMaterialSampler.GetAddressOf()))) {
            return false;
        }

        Core::FString BufferError{};

        if (!mViewBuffer.Create(mDevice.Get(), BufferError)) {
            Core::ErrorHandler::Fatal("Renderer", "View buffer allocation failed");
        }

        if (!mLineViewBuffer.Create(mDevice.Get(), BufferError)) {
            return false;
        }

        if (!mEditorMeshBuffer.Create(mDevice.Get(), BufferError)) {
            Core::ErrorHandler::Fatal("Renderer", "Editor mesh constant buffer allocation failed");
        }

        D3D11_RASTERIZER_DESC Rasterizer{};
        Rasterizer.FillMode = D3D11_FILL_SOLID;
        Rasterizer.CullMode = D3D11_CULL_NONE;
        Rasterizer.DepthClipEnable = true;
        Rasterizer.AntialiasedLineEnable = true;

        if (FAILED(mDevice->CreateRasterizerState(&Rasterizer, mRasterizer.GetAddressOf()))) {
            Core::ErrorHandler::Fatal("Renderer", "Rasterizer allocation failed");
        }

        // 지형과 겹치는 디버그 면의 깊이를 카메라 쪽으로 보정하되 급경사에서 보정량을 제한합니다.
        D3D11_RASTERIZER_DESC DebugMeshRasterizer{Rasterizer};
        DebugMeshRasterizer.DepthBias = -2;
        DebugMeshRasterizer.SlopeScaledDepthBias = -1.0f;
        DebugMeshRasterizer.DepthBiasClamp = -0.00005f;
        if (FAILED(mDevice->CreateRasterizerState(&DebugMeshRasterizer, mDebugMeshRasterizer.GetAddressOf()))) {
            return false;
        }

        Rasterizer.FillMode = D3D11_FILL_WIREFRAME;

        if (FAILED(mDevice->CreateRasterizerState(&Rasterizer, mWireframeRasterizer.GetAddressOf()))) {
            return false;
        }

        Rasterizer.FillMode = D3D11_FILL_SOLID;
        Rasterizer.AntialiasedLineEnable = false;
        Rasterizer.ScissorEnable = true;

        if (FAILED(mDevice->CreateRasterizerState(&Rasterizer, mScissorRasterizer.GetAddressOf()))) {
            return false;
        }

        D3D11_DEPTH_STENCIL_DESC Depth{};
        Depth.DepthEnable = true;
        Depth.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL;
        Depth.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;

        if (FAILED(mDevice->CreateDepthStencilState(&Depth, mDepthEnabled.GetAddressOf()))) {
            Core::ErrorHandler::Fatal("Renderer", "Depth state allocation failed");
        }

        D3D11_DEPTH_STENCIL_DESC GBufferDepth{Depth};
        GBufferDepth.StencilEnable = true;
        GBufferDepth.StencilWriteMask = Renderer::GBuffer::ReceivesDecals | Renderer::GBuffer::Surface | Renderer::GBuffer::Prelit;
        GBufferDepth.FrontFace = {D3D11_STENCIL_OP_KEEP, D3D11_STENCIL_OP_KEEP, D3D11_STENCIL_OP_REPLACE, D3D11_COMPARISON_ALWAYS};
        GBufferDepth.BackFace = GBufferDepth.FrontFace;

        if (!mForwardShading && FAILED(mDevice->CreateDepthStencilState(&GBufferDepth, mGBufferDepth.GetAddressOf()))) {
            return false;
        }

        Depth.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;

        if (FAILED(mDevice->CreateDepthStencilState(&Depth, mDepthReadOnly.GetAddressOf()))) {
            Core::ErrorHandler::Fatal("Renderer", "Depth state allocation failed");
        }

        Depth.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL;
        Depth.DepthFunc = D3D11_COMPARISON_ALWAYS;

        if (FAILED(mDevice->CreateDepthStencilState(&Depth, mDepthAlways.GetAddressOf()))) {
            Core::ErrorHandler::Fatal("Renderer", "Depth state allocation failed");
        }

        Depth.DepthEnable = false;
        Depth.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
        Depth.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;

        Core::ErrorHandler::ReportHRESULT(mDevice->CreateDepthStencilState(&Depth, mDepthDisabled.GetAddressOf()), "Renderer", "Depth state allocation failed", Core::ErrorHandler::EErrorLevel::Critical);

        return true;
    }

    /**
     * @brief 월드 선은 깊이를 기록하고 편집 오버레이 선은 깊이 검사 없이 그립니다.
     */
    void Renderer::FRenderer::DrawLines(const Engine::FPrimitiveDrawInterface* Elements, bool DepthTest) {
        mContext->RSSetState(mRasterizer.Get());
        mLineVertices.clear();

        for (const Engine::FDrawLine& Line : Elements->GetLines()) {
            if (Line.mDepthTest == DepthTest) {
                mLineVertices.emplace_back(Line);
            }
        }

        if (mLineVertices.empty()) {
            return;
        }

        const Uint32 Count{static_cast<Uint32>(mLineVertices.size())};

        Core::FString Error{};

        if (!mLineBuffer.Upload(mContext.Get(), mLineVertices, Error)) {
            Core::ErrorHandler::Fatal("Renderer", Error);

            return;
        }

        mContext->IASetInputLayout(mLineLayout.Get());
        mContext->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        mLineBuffer.Bind(mContext.Get(), 0);

        mContext->VSSetShader(mLineVertexShader.Get(), nullptr, 0);
        mContext->PSSetShader(mLinePixelShader.Get(), nullptr, 0);

        mLineViewBuffer.Bind(mContext.Get(), RenderCore::EShaderStage::Vertex, 0);
        mViewBuffer.Bind(mContext.Get(), RenderCore::EShaderStage::Vertex, 1);
        mContext->OMSetBlendState(mOverlayBlend.Get(), nullptr, 0xFFFFFFFFu);
        mContext->OMSetDepthStencilState(DepthTest ? mDepthEnabled.Get() : mDepthDisabled.Get(), 0);

        mContext->DrawInstanced(6, Count, 0, 0);
        Renderer::RendererStats::Triangles.Add(static_cast<double>(Count) * 2.0);
        mContext->OMSetBlendState(nullptr, nullptr, 0xFFFFFFFFu);

        ++mStats.mDrawCalls;
    }

    /**
     * @brief 고정 에디터 메시의 로컬 정점과 인덱스를 종류별 불변 GPU 버퍼에 업로드합니다.
     */
    bool Renderer::FRenderer::CreateEditorMeshes() {
        for (Index_t Index{}; Index < mEditorMeshes.size(); ++Index) {
            auto Resource{CoreUObject::NewObject<Asset::UStaticMesh>()};

            if (!Resource->SetMeshData(Engine::GetEditorMesh(static_cast<Engine::EEditorMesh>(Index))) || !Resource->CreateResources(mDevice.Get())) {
                return false;
            }

            mEditorMeshes[Index] = std::move(Resource);
        }

        return true;
    }

    /**
     * @brief 깊이 검사 단계에 해당하는 에디터 메시들을 GPU에 제출합니다.
     */
    void Renderer::FRenderer::DrawMeshes(const Engine::FPrimitiveDrawInterface* Elements, bool DepthTest) {
        mContext->RSSetState(mRasterizer.Get());

        mContext->IASetInputLayout(mOverlayLayout.Get());
        mContext->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        mContext->VSSetShader(mGizmoVertexShader.Get(), nullptr, 0);
        mContext->PSSetShader(mGizmoPixelShader.Get(), nullptr, 0);

        mEditorMeshBuffer.Bind(mContext.Get(), RenderCore::EShaderStage::Vertex | RenderCore::EShaderStage::Pixel, 0);
        mContext->OMSetBlendState(mOverlayBlend.Get(), nullptr, 0xFFFFFFFFu);

        if (!Elements->GetDebugMeshes().empty()) {
            DrawTriangles(*Elements, DepthTest);
            mContext->RSSetState(mRasterizer.Get());
        }

        mContext->OMSetDepthStencilState(DepthTest ? mDepthReadOnly.Get() : mDepthEnabled.Get(), 0);
        for (const Engine::FDrawMesh& Draw : Elements->GetMeshes()) {
            if (Draw.mMesh >= Engine::EEditorMesh::Count || Draw.mDepthTest != DepthTest) {
                continue;
            }

            const Asset::UStaticMesh* Mesh{mEditorMeshes[static_cast<Index_t>(Draw.mMesh)].get()};

            if (Mesh == nullptr || !Mesh->HasResources()) {
                continue;
            }

            const bool Shaded{Draw.mMesh == Engine::EEditorMesh::Sphere || Draw.mMesh == Engine::EEditorMesh::BoneOctahedron};
            const Renderer::FEditorMeshConstants Constants{Draw.mWorld, {Draw.mColor.x, Draw.mColor.y, Draw.mColor.z, Draw.mColor.w}, {Shaded ? 1.0f : 0.0f}};

            mEditorMeshBuffer.Update(mContext.Get(), Constants);

            Mesh->BindPositions(mContext.Get());
            mContext->DrawIndexed(Mesh->GetIndexCount(), 0, 0);
            Renderer::RendererStats::Triangles.Add(Mesh->GetIndexCount() / 3);

            ++mStats.mDrawCalls;
        }

        mContext->OMSetBlendState(nullptr, nullptr, 0xFFFFFFFFu);
    }

    void FRenderer::DrawTriangles(const Engine::FPrimitiveDrawInterface& Elements, bool DepthTest) {
        mContext->RSSetState(mDebugMeshRasterizer.Get());
        mContext->OMSetDepthStencilState(DepthTest ? mDepthReadOnly.Get() : mDepthDisabled.Get(), 0);
        mViewBuffer.Bind(mContext.Get(), RenderCore::EShaderStage::Vertex, 1);

        for (const Engine::FDebugMesh& Mesh : Elements.GetDebugMeshes()) {
            if (Mesh.mDepthTest != DepthTest) {
                continue;
            }

            Core::FString Error{};
            if (!mDebugMeshVertices.Upload(mContext.Get(), Mesh.mVertices, Error) ||
                !mDebugMeshIndices.Upload(mContext.Get(), Mesh.mIndices, Error)) {
                Core::ErrorHandler::Fatal("Renderer", Error);
                return;
            }

            const FVector4& Color{Mesh.mColor};
            const FEditorMeshConstants Constants{FMatrix::Identity(), {Color.x, Color.y, Color.z, Color.w}, {}};
            mEditorMeshBuffer.Update(mContext.Get(), Constants);
            mDebugMeshVertices.Bind(mContext.Get(), 0);
            mDebugMeshIndices.Bind(mContext.Get());

            mContext->DrawIndexed(static_cast<Uint32>(Mesh.mIndices.size()), 0, 0);
            RendererStats::Triangles.Add(static_cast<double>(Mesh.mIndices.size() / 3));
            ++mStats.mDrawCalls;
        }
    }

    /**
     * @brief 코드·패스·인스턴싱·스키닝 조합의 GPU 셰이더 인스턴스를 조회합니다.
     */
    std::shared_ptr<Renderer::FShaderInstance> Renderer::FRenderer::GetShaderInstance(const RenderCore::FShaderDescription& Description, Renderer::EMeshPass Pass, bool Instanced, bool Skinned, RenderCore::UShader* SourceShader) {
        Core::FString Diagnostics{};
        Core::FString VariantKey{};
        CoreUObject::TObjectRef<RenderCore::UShader> Code{};

        if (SourceShader != nullptr) {
            if (mShaderManager.Load(*SourceShader, Description, VariantKey, Diagnostics)) {
                Code = SourceShader;
            }
        } else {
            Code = mShaderManager.Load(Description, Diagnostics);

            if (Code != nullptr) {
                VariantKey = Code->GetCacheKey();
            }
        }

        if (!Diagnostics.empty()) {
            Core::ErrorHandler::Report("Shader", Diagnostics, Core::ErrorHandler::EErrorLevel::Warning);
        }

        if (Code == nullptr) {
            return nullptr;
        }

        const auto Handle{Code.GetHandle()};
        const Core::FString Key{std::to_string(Handle.mIndex) + ":" + std::to_string(Handle.mGeneration) + "|" + VariantKey + "|" + std::to_string(static_cast<Uint32>(Pass)) + (Instanced ? "|Instanced" : "|Single") + (Skinned ? "|Skinned" : "|Static")};
        const auto Existing{mShaderInstances.find(Key)};
        std::shared_ptr<Renderer::FShaderInstance> Shader{Existing != mShaderInstances.end() ? Existing->second : std::make_shared<Renderer::FShaderInstance>(Code, VariantKey, Pass, Instanced, Skinned)};

        if (!Shader->CreateResources(mDevice.Get(), Diagnostics)) {
            Core::ErrorHandler::Report("Shader", Diagnostics, Core::ErrorHandler::EErrorLevel::Warning);

            return nullptr;
        }

        if (Existing == mShaderInstances.end()) {
            mShaderInstances.emplace(Key, Shader);
        }

        return Shader;
    }

    /**
     * @brief 머티리얼별 GPU 파이프라인을 반환합니다.
     */
    const Renderer::FLandscapeResources* Renderer::FRenderer::GetLandscapeResources() const {
        return mLandscapeResources.get();
    }

    Renderer::FMaterialPipeline* Renderer::FRenderer::GetMaterialPipeline(const Asset::UMaterial& Material, Engine::EViewMode Mode, bool Skinned, bool ReceiveShadows, bool Cloth, bool ParticleMesh, bool Landscape) {
        Cloth = Cloth && Skinned;
        ParticleMesh = ParticleMesh && !Skinned;
        Landscape = Landscape && !Skinned && !ParticleMesh;

        if (Engine::IsBufferVisualization(Mode) && Mode != Engine::EViewMode::WorldNormal && Mode != Engine::EViewMode::SceneDepth) {
            Mode = Engine::EViewMode::Lit_Phong;
        }

        RenderCore::UShader* Shader{Material.GetShader().Get()};

        if (Shader == nullptr) {
            return nullptr;
        }

        const std::filesystem::path RelativePath{Core::FilePath::FromUtf8(Shader->GetSourcePath()).lexically_normal()};
        Core::FString ShaderPath{Core::FilePath::ToGenericUtf8(RelativePath)};
        std::transform(ShaderPath.begin(), ShaderPath.end(), ShaderPath.begin(), [](unsigned char Character) {
            return static_cast<char>(std::tolower(Character));
        });

        const bool Unlit{Mode == Engine::EViewMode::Unlit || (Shader->IsUnlit() && Mode != Engine::EViewMode::WorldNormal)};
        const Engine::EViewMode PixelMode{Unlit ? Engine::EViewMode::Unlit : Mode == Engine::EViewMode::Lit_Gouraud || Mode == Engine::EViewMode::Lit_Lambert || Mode == Engine::EViewMode::WorldNormal ? Mode : Engine::EViewMode::Lit_Phong};
        const bool Shadowed{ReceiveShadows && !Unlit && (Mode == Engine::EViewMode::Lit_Lambert || Mode == Engine::EViewMode::Lit_Phong)};
        const bool NormalMap{Material.GetNormalMapTexture() != nullptr};
        const bool Translucent{Material.GetBlendMode() != Asset::EBlendMode::Opaque};
        const Renderer::EMeshPass Pass{Translucent ? Renderer::EMeshPass::TranslucencyMeshPass : Renderer::EMeshPass::OpaqueMeshPass};
        // 지형은 컴포넌트마다 정점 버퍼가 달라 묶어 그릴 수 없으므로 스키닝처럼 객체 상수 버퍼(b0)로 한 번씩 그립니다.
        const bool Instanced{!Skinned && !Landscape};
        const auto ShaderHandle{Shader->GetHandle()};
        const Core::FString Key{Shader->GetGuid().ToString() + "|" + std::to_string(ShaderHandle.mIndex) + ":" + std::to_string(ShaderHandle.mGeneration) + "|" + ShaderPath + "|" + Shader->GetEntryPoint() + (Shader->WritesGBuffer() ? "|GBuffer" : "|Forward") + (Material.IsTwoSided() ? "|TwoSided" : "|OneSided") + "|" + std::to_string(static_cast<Uint32>(PixelMode)) + (NormalMap ? "|NormalMap" : "|VertexNormal") + (Skinned ? "|Skinned" : ParticleMesh ? "|ParticleMesh" : Landscape ? "|Landscape" : "|Static") + (Cloth ? "|Cloth" : "") + (Shadowed ? "|Shadowed" : "|Unshadowed") + (Translucent ? "|Translucent" : "|Opaque")};
        const auto Existing{mMaterialPipelines.find(Key)};

        if (Existing != mMaterialPipelines.end()) {
            return Existing->second.get();
        }

        if (mShadersDirty) {
            return nullptr;
        }

        const std::filesystem::path VertexSource{mShaderDirectory / (ParticleMesh ? "ParticleMesh.vs.hlsl" : Skinned ? "SkinnedMesh.vs.hlsl" : Landscape ? "LandscapeMesh.vs.hlsl" : "StaticMesh.vs.hlsl")};
        const bool OverridePixel{Mode == Engine::EViewMode::Unlit || Mode == Engine::EViewMode::WorldNormal};
        const bool WritesGBuffer{!mForwardShading && !Translucent && (Shader->WritesGBuffer() || OverridePixel)};
        Core::FString PathError{};
        const auto PixelSource{OverridePixel ? mShaderDirectory / "Lit.hlsl" : mAssets->ResolvePath(RelativePath, PathError)};

        if (PixelSource.empty()) {
            MACAW_LOG(LogRenderer, Error, "Cannot resolve shader '{}': {}", ShaderPath, PathError);

            return nullptr;
        }

        RenderCore::FShaderDescription VertexDescription{};
        VertexDescription.mSourcePath = VertexSource;
        VertexDescription.mIncludeDirectories = {VertexSource.parent_path(), mShaderDirectory};
        VertexDescription.mEntryPoint = "VertexMain";
        VertexDescription.mTargetProfile = "vs_5_0";

        // 천 섹션은 스키닝한 정점을 천 입자 위치로 옮기는 코드를 함께 컴파일합니다.
        if (Cloth) {
            VertexDescription.mMacros.push_back({"MacawCloth", "1"});
        }

        if (ParticleMesh) {
            VertexDescription.mMacros.push_back({"MACAW_PARTICLE_COLOR", "1"});
        }

        // 입력 레이아웃을 지형 정점 배치로 만들라는 표시입니다(FShaderInstance::CreateResources가 읽음).
        if (Landscape) {
            VertexDescription.mMacros.push_back({"MACAW_LANDSCAPE", "1"});
        }

        if (PixelMode == Engine::EViewMode::Lit_Gouraud) {
            VertexDescription.mMacros.push_back({"LIGHTING_MODEL_GOURAUD", "1"});

            if (NormalMap) {
                VertexDescription.mMacros.push_back({"HAS_NORMAL_MAP", "1"});
            }
        }

        RenderCore::FShaderDescription PixelDescription{};
        PixelDescription.mSourcePath = PixelSource;
        PixelDescription.mIncludeDirectories = {PixelSource.parent_path()};

        if (!OverridePixel && Core::FilePath::GetContentMount(RelativePath) == Core::FilePath::EContentMount::Game) {
            PixelDescription.mIncludeDirectories.push_back(mAssets->GetContentRoot() / "Shaders");
        }

        PixelDescription.mIncludeDirectories.push_back(mShaderDirectory);
        PixelDescription.mEntryPoint = OverridePixel ? "PixelMain" : Shader->GetEntryPoint();
        PixelDescription.mTargetProfile = "ps_5_0";

        if (Landscape) {
            PixelDescription.mMacros.push_back({"MACAW_LANDSCAPE", "1"});
        }

        if (WritesGBuffer) {
            PixelDescription.mMacros.push_back({"MACAW_GBUFFER", "1"});
        }

        if (PixelMode == Engine::EViewMode::Unlit) {
            PixelDescription.mMacros.push_back({"MACAW_UNLIT", "1"});
        } else if (PixelMode == Engine::EViewMode::WorldNormal) {
            PixelDescription.mMacros.push_back({"WORLD_NORMAL", "1"});
        } else {
            const char* Model{PixelMode == Engine::EViewMode::Lit_Gouraud ? "LIGHTING_MODEL_GOURAUD" : PixelMode == Engine::EViewMode::Lit_Lambert ? "LIGHTING_MODEL_LAMBERT" : "LIGHTING_MODEL_PHONG"};

            PixelDescription.mMacros.push_back({Model, "1"});
        }

        if (NormalMap) {
            PixelDescription.mMacros.push_back({"HAS_NORMAL_MAP", "1"});
        }

        if (Shadowed) {
            PixelDescription.mMacros.push_back({"MACAW_RECEIVE_SHADOWS", "1"});
        }

#ifdef _DEBUG
        VertexDescription.mCompileFlags |= D3DCOMPILE_DEBUG | D3DCOMPILE_SKIP_OPTIMIZATION;
        PixelDescription.mCompileFlags |= D3DCOMPILE_DEBUG | D3DCOMPILE_SKIP_OPTIMIZATION;
#else
        VertexDescription.mCompileFlags |= D3DCOMPILE_OPTIMIZATION_LEVEL3;
        PixelDescription.mCompileFlags |= D3DCOMPILE_OPTIMIZATION_LEVEL3;
#endif

        std::shared_ptr<Renderer::FShaderInstance> Vertex{GetShaderInstance(VertexDescription, Pass, Instanced, Skinned)};
        std::shared_ptr<Renderer::FShaderInstance> Pixel{GetShaderInstance(PixelDescription, Pass, false, false, Shader)};
        std::unique_ptr<Renderer::FMaterialPipeline> Pipeline{};

        if (Vertex != nullptr && Pixel != nullptr) {
            Pipeline = std::make_unique<Renderer::FMaterialPipeline>(Pass, std::move(Vertex), std::move(Pixel), Material.IsTwoSided(), Instanced, Skinned, WritesGBuffer);

            Core::FString Diagnostics{};

            if (!Pipeline->CreateResources(mDevice.Get(), Diagnostics)) {
                Core::ErrorHandler::Report("Material", Diagnostics, Core::ErrorHandler::EErrorLevel::Warning);
                Pipeline.reset();
            }
        }

        Renderer::FMaterialPipeline* Result{Pipeline.get()};

        mMaterialPipelines.emplace(Key, std::move(Pipeline));

        return Result;
    }

    /**
     * @brief 머티리얼이 없는 메시가 사용할 기본 머티리얼을 반환합니다.
     */
    Asset::UMaterial* Renderer::FRenderer::GetDefaultMaterial() const {
        return mDefaultMaterial.get();
    }

    /**
     * @brief 그림자 아틀라스 깊이 패스에 사용할 깊이 전용 파이프라인을 반환합니다.
     */
    Renderer::FMaterialPipeline* Renderer::FRenderer::GetDepthPipeline(bool Skinned, bool Cloth, bool Landscape) {
        Cloth = Cloth && Skinned;
        Landscape = Landscape && !Skinned;

        // 지형은 컴포넌트마다 정점 버퍼가 달라 묶어 그릴 수 없으므로 스키닝처럼 객체 상수(b0)의 World로 한 번씩 그립니다.
        const bool Instanced{!Skinned && !Landscape};
        const Core::FString Key{Skinned ? (Cloth ? "shaders/depth.hlsl|depth|skinned|cloth" : "shaders/depth.hlsl|depth|skinned") : Landscape ? "shaders/depth.hlsl|depth|landscape" : "shaders/depth.hlsl|depth"};
        const auto Existing{mMaterialPipelines.find(Key)};

        if (Existing != mMaterialPipelines.end()) {
            return Existing->second.get();
        }

        if (mShadersDirty) {
            return nullptr;
        }

        RenderCore::FShaderDescription Description{};
        Description.mSourcePath = mShaderDirectory / "Depth.hlsl";
        Description.mIncludeDirectories = {Description.mSourcePath.parent_path(), mShaderDirectory};
        // 지형은 두 매크로를 모두 넣지 않아 Depth.hlsl의 객체 상수 경로(World)를 씁니다.
        // MACAW_LANDSCAPE는 입력 레이아웃을 지형 배치로 고르는 표시입니다(그림자에서는 위치만 읽어 정적 메시와 같은 모양).
        if (Landscape) {
            Description.mMacros.push_back({"MACAW_LANDSCAPE", "1"});
        } else {
            Description.mMacros.push_back({Skinned ? "MacawSkinned" : "MacawInstanced", "1"});
        }

        if (Cloth) {
            Description.mMacros.push_back({"MacawCloth", "1"});
        }
        Description.mEntryPoint = "VertexMain";
        Description.mTargetProfile = "vs_5_0";

#ifdef _DEBUG
        Description.mCompileFlags |= D3DCOMPILE_DEBUG | D3DCOMPILE_SKIP_OPTIMIZATION;
#else
        Description.mCompileFlags |= D3DCOMPILE_OPTIMIZATION_LEVEL3;
#endif

        std::shared_ptr<Renderer::FShaderInstance> Vertex{GetShaderInstance(Description, Renderer::EMeshPass::ShadowDepth, Instanced, Skinned)};
        std::unique_ptr<Renderer::FMaterialPipeline> Pipeline{};

        if (Vertex != nullptr) {
            Pipeline = std::make_unique<Renderer::FMaterialPipeline>(Renderer::EMeshPass::ShadowDepth, std::move(Vertex), nullptr, true, Instanced, Skinned);

            Core::FString Diagnostics{};

            if (!Pipeline->CreateResources(mDevice.Get(), Diagnostics)) {
                Core::ErrorHandler::Report("Shadow", Diagnostics, Core::ErrorHandler::EErrorLevel::Warning);
                Pipeline.reset();
            }
        }

        Renderer::FMaterialPipeline* Result{Pipeline.get()};

        mMaterialPipelines.emplace(Key, std::move(Pipeline));

        return Result;
    }

    /**
     * @brief 장면 패스의 타일 조명 자원과 그림자 아틀라스를 업로드·바인딩합니다.
     */
    bool Renderer::FRenderer::PrepareLighting(const Engine::FSceneViewFamily& Family) {
        const auto* Scene{static_cast<const Renderer::FScene*>(Family.mScene)};

        return mLightingResources != nullptr && mLightingResources->Upload(mDevice.Get(), mContext.Get(), Scene->GetLights(), Family.mView, mShadowResources != nullptr ? std::span<const Core::TStaticArray<Uint32, 2>>{mShadowResources->GetLightRanges()} : std::span<const Core::TStaticArray<Uint32, 2>>{});
    }

    /**
     * @brief 조명과 그림자 샘플링에 사용한 셰이더 리소스 바인딩을 해제합니다.
     */
    void Renderer::FRenderer::FinishLighting() {
        if (mShadowResources != nullptr) {
            mShadowResources->Unbind(mContext.Get());
        }

        if (mLightingResources != nullptr) {
            mLightingResources->Unbind(mContext.Get());
        }
    }

    /**
     * @brief 패스 타깃의 색상과 깊이·스텐실을 지웁니다.
     */
    void Renderer::FRenderer::ClearTarget(const Renderer::FPassTarget& Target, const float* Color) {
        if (Target.mScissor.has_value()) {
            if (Target.mDepth == nullptr) {
                return;
            }

            mContext->OMSetRenderTargets(0, nullptr, Target.mDepth);
            mContext->RSSetViewports(1, &Target.mViewport);
            mContext->RSSetScissorRects(1, &*Target.mScissor);
            mContext->RSSetState(mScissorRasterizer.Get());
            mContext->OMSetDepthStencilState(mDepthAlways.Get(), 0);
            mContext->OMSetBlendState(nullptr, nullptr, 0xFFFFFFFFu);
            mContext->IASetInputLayout(nullptr);
            mContext->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
            mContext->VSSetShader(mDepthClearVertexShader.Get(), nullptr, 0);
            mContext->PSSetShader(nullptr, nullptr, 0);
            mContext->Draw(3, 0);

            return;
        }

        if (Color != nullptr && Target.mColor != nullptr) {
            mContext->ClearRenderTargetView(Target.mColor, Color);
        }

        if (Target.mDepth != nullptr) {
            mContext->ClearDepthStencilView(Target.mDepth, D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL, 1.0f, 0);
        }
    }

    bool FRenderer::CopyCheckerboardBackground(Asset::UTexture2D& Target) {
        const Uint32 Width{Target.GetSizeX()};
        const Uint32 Height{Target.GetSizeY()};

        if (Width == 0 || Height == 0 || Target.GetTexture() == nullptr || Target.GetFormat() != Asset::ETextureFormat::RGBA8) {
            return false;
        }

        D3D11_TEXTURE2D_DESC Cached{};

        if (mCheckerboardBackground != nullptr) {
            mCheckerboardBackground->GetDesc(&Cached);
        }

        if (Cached.Width != Width || Cached.Height != Height) {
            using FPixel = Core::TStaticArray<Uint8, 4>;

            constexpr Uint32 Squares{8};
            constexpr FPixel Dark{21, 27, 36, 255};
            constexpr FPixel Light{31, 39, 50, 255};
            Core::TArray<FPixel> Pixels{static_cast<std::size_t>(Width) * Height};

            for (Uint32 Y{}; Y < Height; ++Y) {
                const Uint32 Row{Y * Squares / Height};

                for (Uint32 X{}; X < Width; ++X) {
                    const Uint32 Column{X * Squares / Width};
                    Pixels[static_cast<std::size_t>(Y) * Width + X] = (Row + Column) % 2 == 0 ? Dark : Light;
                }
            }

            D3D11_TEXTURE2D_DESC Description{};
            Description.Width = Width;
            Description.Height = Height;
            Description.MipLevels = 1;
            Description.ArraySize = 1;
            Description.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
            Description.SampleDesc.Count = 1;
            Description.Usage = D3D11_USAGE_IMMUTABLE;
            Description.BindFlags = D3D11_BIND_SHADER_RESOURCE;

            const D3D11_SUBRESOURCE_DATA Data{Pixels.data(), static_cast<UINT>(Width * sizeof(FPixel)), 0};
            Microsoft::WRL::ComPtr<ID3D11Texture2D> Background{};

            if (FAILED(mDevice->CreateTexture2D(&Description, &Data, Background.GetAddressOf()))) {
                return false;
            }

            mCheckerboardBackground = std::move(Background);
        }

        mContext->OMSetRenderTargets(0, nullptr, nullptr);
        mContext->CopyResource(Target.GetTexture(), mCheckerboardBackground.Get());

        return true;
    }

    /**
     * @brief 그림자 맵마다 캐시된 아틀라스 타일이 현재 상태와 다를 때만 타일을 지우고 깊이를 다시 그립니다.
     */
    void Renderer::FRenderer::DrawShadowDepths(const Renderer::FScene& Scene, const Engine::FSceneViewFamily& Family) {
        const std::span<const Renderer::FGpuShadow> Maps{mShadowResources->GetMaps()};
        const Renderer::FMaterialPipeline* DepthPipeline{Maps.empty() ? nullptr : GetDepthPipeline()};
        bool HasSkinned{};

        for (const Renderer::FScenePrimitive& Primitive : Scene.GetPrimitives()) {
            if (Primitive.mProxy.mSkeletalMesh != nullptr) {
                HasSkinned = true;

                break;
            }
        }

        const Renderer::FMaterialPipeline* SkinDepthPipeline{!Maps.empty() && HasSkinned ? GetDepthPipeline(true) : nullptr};

        // 두 깊이 셰이더 중 하나만 바뀌어도 이전 실루엣을 캐시에서 재사용하지 않습니다.
        const Uint64 DepthShaderRevision{std::max(DepthPipeline != nullptr ? DepthPipeline->GetVertexRevision() : 0, SkinDepthPipeline != nullptr ? SkinDepthPipeline->GetVertexRevision() : 0)};

        for (Index_t Index{}; Index < Maps.size(); ++Index) {
            const Renderer::FShadowTileStamp Stamp{mShadowResources->MakeTileStamp(Index, DepthShaderRevision)};

            if (mShadowResources->IsTileCurrent(Index, Stamp)) {
                ++mStats.mShadowCachedTiles;

                continue;
            }

            ClearTarget(mShadowResources->GetClearTarget(Index), nullptr);

            Renderer::FMeshPassParameters ShadowParameters{};
            ShadowParameters.mTarget = mShadowResources->GetTarget(Index);
            ShadowParameters.mViewProjection = Maps[Index].mViewProjection;
            ShadowParameters.mRasterizer = mShadowDepthPass->GetRasterizer(Stamp.mBiasPreset, Stamp.mSlopeBiasPreset);

            if (DepthPipeline != nullptr && DrawMeshPass(*mShadowDepthPass, Scene, Family, ShadowParameters)) {
                mShadowResources->CommitTile(Index, Stamp);
            }
        }
    }

    /**
     * @brief 메시 패스 인스턴스가 만든 드로 목록을 패스 타깃에 그립니다.
     */
    bool Renderer::FRenderer::DrawMeshPass(Renderer::FMeshPass& Pass, const Renderer::FScene& Scene, const Engine::FSceneViewFamily& Family, const Renderer::FMeshPassParameters& Parameters, bool MarkDecalReceivers) {
        static Core::FStat OpaquePassTime{"render", "Opaque mesh pass CPU (inclusive)", Core::EStatUnit::Milliseconds};
        static Core::FStat ShadowPassTime{"shadow", "Shadow depth pass CPU (inclusive)", Core::EStatUnit::Milliseconds};
        const bool OpaquePass{Pass.GetType() == Renderer::EMeshPass::OpaqueMeshPass};
        const Core::FScopedStatTimer StatTimer{OpaquePass ? OpaquePassTime : ShadowPassTime};

        const Renderer::FPassTarget& Target{Parameters.mTarget};
        mContext->OMSetRenderTargets(static_cast<UINT>(Parameters.mColorAttachments.size()), Parameters.mColorAttachments.data(), Target.mDepth);
        mContext->RSSetViewports(1, &Target.mViewport);

        if (Target.mScissor.has_value()) {
            mContext->RSSetScissorRects(1, &*Target.mScissor);
        }

        mContext->RSSetState(mRasterizer.Get());
        mContext->OMSetDepthStencilState(mDepthEnabled.Get(), 0);
        mContext->OMSetBlendState(nullptr, nullptr, 0xFFFFFFFFu);
        mContext->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

        mViewBuffer.Update(mContext.Get(), Parameters.mViewProjection);
        mViewBuffer.Bind(mContext.Get(), RenderCore::EShaderStage::Vertex | RenderCore::EShaderStage::Pixel, 1);

        Core::TArray<Renderer::FMeshDrawCommand> Commands{};
        Uint32 Primitives{};
        const bool Built{Pass.BuildCommands(Scene, Family, Parameters.mViewProjection, Commands, Primitives)};

        if (Built) {
            ID3D11RasterizerState* Rasterizer{OpaquePass && Family.mViewMode == Engine::EViewMode::Wireframe ? mWireframeRasterizer.Get() : Parameters.mRasterizer};
            const Uint32 DrawCalls{SubmitMeshCommands(Rasterizer, Pass.GetType(), Commands, MarkDecalReceivers)};

            (OpaquePass ? mStats.mDrawCalls : mStats.mShadowDrawCalls) += DrawCalls;
            mStats.mVisiblePrimitives += OpaquePass ? Primitives : 0u;
        }

        if (OpaquePass) {
            mStats.mTransformUpdates += Scene.TakeTransformUpdates();
        }

        return Built;
    }

    ID3D11BlendState* Renderer::FRenderer::GetTranslucencyBlendState(const Asset::UMaterial* Material) const {
        return Material != nullptr && Material->GetBlendMode() == Asset::EBlendMode::Additive ? mAdditiveBlend.Get() : mOverlayBlend.Get();
    }

    /**
     * @brief 정렬된 드로 목록을 상태 변경을 줄여 제출하고 인스턴스를 묶어 그립니다.
     */
    Uint32 Renderer::FRenderer::SubmitMeshCommands(ID3D11RasterizerState* Rasterizer, Renderer::EMeshPass Pass, std::span<const Renderer::FMeshDrawCommand> Commands, bool MarkDecalReceivers) {
        const bool OpaquePass{Pass == Renderer::EMeshPass::OpaqueMeshPass};
        const bool TranslucencyPass{Pass == Renderer::EMeshPass::TranslucencyMeshPass};
        const bool SurfacePass{Pass != Renderer::EMeshPass::ShadowDepth};
        const auto ReceivesDecals{[](const Renderer::FMeshDrawCommand& Command) {
            return Command.mParticleInstance == nullptr && Command.mPrimitive->mProxy.mReceivesDecals;
        }};

        if (std::any_of(Commands.begin(), Commands.end(), [](const Renderer::FMeshDrawCommand& Command) {
            return Command.mPipeline->IsInstanced();
        })) {
            Core::TArray<Renderer::FMeshInstanceData> Instances{};
            Instances.reserve(Commands.size());

            for (const Renderer::FMeshDrawCommand& Command : Commands) {
                const Engine::FParticleMeshInstance* Particle{Command.mParticleInstance};
                if (Particle != nullptr) {
                    Instances.push_back({{Particle->mWorld, Particle->mWorldInverse}, Particle->mColor});
                } else {
                    Instances.push_back({Command.mPrimitive->mObjectConstants});
                }
            }

            Core::FString Error{};

            if (!mMeshInstanceBuffer.Upload(mContext.Get(), Instances, Error)) {
                Core::ErrorHandler::Fatal("Renderer", Error);
            }

            mMeshInstanceBuffer.Bind(mContext.Get(), 4);
        }

        Renderer::FMaterialPipeline* LastPipeline{};
        Asset::UMaterial* LastMaterial{};
        Asset::UStaticMesh* LastMesh{};
        Uint32 LastStencil{};
        Uint32 DrawCalls{};

        for (Index_t First{}; First < Commands.size();) {
            const Renderer::FMeshDrawCommand& Command{Commands[First]};
            const bool Receives{ReceivesDecals(Command)};
            Index_t End{static_cast<Index_t>(First + 1)};

            if (Command.mPipeline->IsInstanced() && (!TranslucencyPass || Command.mParticleInstance != nullptr)) {
                while (End < Commands.size() && Commands[End].mPipeline == Command.mPipeline && Commands[End].mMaterial == Command.mMaterial && Commands[End].mMesh == Command.mMesh && Commands[End].mFirstIndex == Command.mFirstIndex && Commands[End].mIndexCount == Command.mIndexCount) {
                    if ((TranslucencyPass && Commands[End].mParticleInstance == nullptr) || (MarkDecalReceivers && ReceivesDecals(Commands[End]) != Receives)) {
                        break;
                    }

                    ++End;
                }
            }

            const Uint32 InstanceCount{static_cast<Uint32>(End - First)};

            if (OpaquePass && !mForwardShading) {
                const Uint32 SurfaceStencil{Command.mPipeline->WritesGBuffer() ? Renderer::GBuffer::Surface : Renderer::GBuffer::Prelit};
                const Uint32 Stencil{SurfaceStencil | (MarkDecalReceivers && Receives ? Renderer::GBuffer::ReceivesDecals : 0u)};

                if (LastStencil != Stencil) {
                    mContext->OMSetDepthStencilState(mGBufferDepth.Get(), Stencil);
                    LastStencil = Stencil;
                }
            }

            if (Command.mPipeline->IsSkinned()) {
                // 같은 형상을 공유해도 객체마다 본 팔레트를 다시 바인딩합니다.
                // 가중치 정점 버퍼는 5번 입력 슬롯, 본 팔레트는 정점 셰이더의 t10(Skinning.hlsl의 SkinBones)에 연결합니다.
                Command.mPrimitive->mProxy.mSkeletalMesh->BindSkinWeights(mContext.Get(), 5);
                Command.mPrimitive->mSkinBuffer.Bind(mContext.Get(), RenderCore::EShaderStage::Vertex, 10);
            }

            // 천 섹션은 정점별 입자 삼각형 정보(t11), 입자 위치와 법선(t12), 천 상수(b5)를 Cloth.hlsl에 연결합니다.
            if (Command.mClothAssetIndex != InvalidIndex) {
                const auto Resources{Command.mPrimitive->mClothResources.find(Command.mClothAssetIndex)};

                if (Resources != Command.mPrimitive->mClothResources.end()) {
                    Command.mPrimitive->mProxy.mSkeletalMesh->BindClothVertices(mContext.Get(), 11);
                    Resources->second.mParticles.Bind(mContext.Get(), RenderCore::EShaderStage::Vertex, 12);
                    Resources->second.mConstants.Bind(mContext.Get(), RenderCore::EShaderStage::Vertex, 5);
                }
            }

            if (LastPipeline != Command.mPipeline) {
                if (SurfacePass) {
                    Renderer::RendererStats::PipelineBinds.Add();
                }

                Command.mPipeline->Bind(mContext.Get(), Rasterizer);

                LastPipeline = Command.mPipeline;
                LastMaterial = nullptr;
            }

            if (Command.mMaterial != nullptr && LastMaterial != Command.mMaterial) {
                Renderer::RendererStats::MaterialBinds.Add();

                if (TranslucencyPass) {
                    mContext->OMSetBlendState(GetTranslucencyBlendState(Command.mMaterial), nullptr, 0xFFFFFFFFu);
                }

                Asset::UTexture2D* Texture{Command.mMaterial->GetBaseColorTexture()};
                ID3D11ShaderResourceView* Resource{Texture != nullptr ? Texture->GetShaderResourceView() : mDefaultMaterialTexture->GetShaderResourceView()};
                ID3D11SamplerState* Sampler{mMaterialSampler.Get()};

                Command.mMaterial->BindConstants(mContext.Get(), RenderCore::EShaderStage::Vertex | RenderCore::EShaderStage::Pixel, 2);

                Asset::UTexture2D* NormalTexture{Command.mMaterial->GetNormalMapTexture()};
                ID3D11ShaderResourceView* NormalResource{NormalTexture != nullptr ? NormalTexture->GetShaderResourceView() : nullptr};

                mContext->PSSetShaderResources(0, 1, &Resource);
                mContext->VSSetShaderResources(1, 1, &NormalResource);
                mContext->PSSetShaderResources(1, 1, &NormalResource);

                const Core::TStaticArray<Asset::UTexture2D*, 3> LightingTextures{Command.mMaterial->GetSpecularTexture(), Command.mMaterial->GetEmissiveTexture(), Command.mMaterial->GetReflectionTexture()};
                const Core::TStaticArray<ID3D11ShaderResourceView*, 3> LightingResources{LightingTextures[0] != nullptr ? LightingTextures[0]->GetShaderResourceView() : nullptr, LightingTextures[1] != nullptr ? LightingTextures[1]->GetShaderResourceView() : nullptr, LightingTextures[2] != nullptr ? LightingTextures[2]->GetShaderResourceView() : nullptr};

                mContext->PSSetShaderResources(7, static_cast<UINT>(LightingResources.size()), LightingResources.data());

                mContext->VSSetSamplers(0, 1, &Sampler);
                mContext->PSSetSamplers(0, 1, &Sampler);

                LastMaterial = Command.mMaterial;
            }

            if (Command.mMesh == nullptr && Command.mPrimitive->mProxy.mLandscape != nullptr) {
                // 지형은 컴포넌트마다 정점 버퍼(슬롯 0)가 다르고 인덱스 버퍼는 FLandscapeResources 하나를 함께 씁니다.
                if (SurfacePass) {
                    Renderer::RendererStats::MeshBinds.Add();
                    const auto& Proxy{Command.mPrimitive->mProxy};
                    mLandscapeResources->BindLayers(
                        mDevice.Get(), mContext.Get(),
                        Proxy.mLandscapeTextures.get(), Proxy.mLandscapeTileSizes);
                }

                Command.mPrimitive->mLandscapeVertices.Bind(mContext.Get(), 0);
                mLandscapeResources->GetIndexBuffer().Bind(mContext.Get());

                LastMesh = nullptr;
            } else if (LastMesh != Command.mMesh) {
                if (SurfacePass) {
                    Renderer::RendererStats::MeshBinds.Add();
                }

                Command.mMesh->Bind(mContext.Get());

                LastMesh = Command.mMesh;
            }

            const UINT FirstIndex{static_cast<UINT>(Command.mFirstIndex)};

            if (Command.mPipeline->IsInstanced()) {
                mContext->DrawIndexedInstanced(Command.mIndexCount, InstanceCount, FirstIndex, 0, static_cast<UINT>(First));
            } else {
                Command.mPrimitive->mObjectBuffer.Bind(mContext.Get(), RenderCore::EShaderStage::Vertex | RenderCore::EShaderStage::Pixel, 0);

                mContext->DrawIndexed(Command.mIndexCount, FirstIndex, 0);
            }

            if (SurfacePass) {
                Renderer::RendererStats::Triangles.Add(static_cast<double>(Command.mIndexCount / 3) * InstanceCount);
            }

            ++DrawCalls;
            First = End;
        }

        mMeshInstanceBuffer.Unbind(mContext.Get(), 4);
        Asset::USkeletalMesh::UnbindSkinWeights(mContext.Get(), 5);
        Renderer::FScenePrimitive::FSkinBuffer::Unbind(mContext.Get(), RenderCore::EShaderStage::Vertex, 10);
        Asset::USkeletalMesh::UnbindClothVertices(mContext.Get(), 11);
        Renderer::FScenePrimitive::FClothParticleBuffer::Unbind(mContext.Get(), RenderCore::EShaderStage::Vertex, 12);
        RenderCore::TConstantBuffer<Renderer::FClothConstants>::Unbind(mContext.Get(), RenderCore::EShaderStage::Vertex, 5);


        if (SurfacePass) {
            ID3D11ShaderResourceView* Empty{};

            mContext->PSSetShaderResources(0, 1, &Empty);
            mContext->VSSetShaderResources(1, 1, &Empty);
            mContext->PSSetShaderResources(1, 1, &Empty);

            const Core::TStaticArray<ID3D11ShaderResourceView*, 3> EmptyLightingResources{};

            mContext->PSSetShaderResources(7, static_cast<UINT>(EmptyLightingResources.size()), EmptyLightingResources.data());
        }

        return DrawCalls;
    }

}
