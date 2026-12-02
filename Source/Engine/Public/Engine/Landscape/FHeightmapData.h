/**
 * @file FHeightmapData.h
 * @brief 지형 렌더·충돌·내비·높이 질의가 함께 쓰는 단일 높이 데이터입니다. Y-up 변환은 Engine/AI/Navigation/NavCoordinates.h에 있습니다.
 * @ingroup Engine
 */

#pragma once

#include "Core/Types.h"
#include "Core/Math/FVector.h"
#include "Core/Math/FVector2.h"

#include <cstdint>
#include <filesystem>
#include <optional>

struct FRay;

namespace Engine {

    /**
     * @brief 하이트맵 레이캐스트가 처음 닿은 삼각형의 정보입니다. 모두 지형 로컬 기준입니다.
     */
    struct FHeightmapHit {
        /** @brief 닿은 광선 위치 t입니다. 위치 = Ray.mOrigin + Ray.mDirection * t */
        float mTime{};

        /** @brief 닿은 지형 로컬 위치입니다. */
        FVector mLocation{};

        /** @brief 닿은 삼각형의 지형 로컬 면 노멀(길이 1, 위쪽)입니다. */
        FVector mNormal{};

        /** @brief 닿은 칸의 X 번호입니다. 칸 (X, Y)는 격자점 X ~ X + 1, Y ~ Y + 1 사이입니다. */
        Int32 mCellX{};

        /** @brief 닿은 칸의 Y 번호입니다. */
        Int32 mCellY{};
    };

    /**
     * @brief CPU에 한 벌만 두는 16bit 하이트맵입니다. 모든 시스템이 이 데이터에서 높이를 읽습니다.
     */
    struct FHeightmapData {
    public:
        /**
         * @brief Raw 값 1당 로컬 높이입니다. 언리얼 LANDSCAPE_ZSCALE(LandscapeDataAccess.h:13)과 같습니다.
         */
        static constexpr float LocalZScale{1.0f / 128.0f};

        /**
         * @brief 로컬 높이 0에 대응하는 Raw 값입니다. 언리얼 MidValue(LandscapeDataAccess.h:27)와 같습니다.
         */
        static constexpr float MidValue{32768.0f};

        /**
         * @brief Raw 0 ~ 65535가 차지하는 로컬 높이 폭입니다. 65535 / 128 ≈ 512이며 스케일 Z를 곱하면 월드 높이 폭(m)이 됩니다.
         */
        static constexpr float LocalHeightSpan{65535.0f * LocalZScale};

        /**
         * @brief 격자 좌표 (X, Y) 샘플의 지형 로컬 위치를 계산합니다. 격자 → 로컬 변환은 이 함수 하나만 씁니다.
         * @param[in] X 격자 X 인덱스입니다. 0 이상 mWidth 미만이어야 합니다.
         * @param[in] Y 격자 Y 인덱스입니다. 0 이상 mHeight 미만이어야 합니다.
         * @return 지형 로컬 위치입니다. 언리얼처럼 X, Y는 격자 번호 그대로(샘플 간격 1)이고 Z는 GetGridHeight입니다.
         *         월드로는 ALandscape가 액터 변환(스케일 X, Y = 간격 m, 스케일 Z = 높이 배율)으로 옮깁니다.
         */
        FVector GridToLocal(Int32 X, Int32 Y) const;

        /**
         * @brief 격자 좌표 (X, Y) 샘플의 로컬 높이입니다. Raw → 높이 변환은 이 함수 하나만 씁니다.
         * @details 언리얼 LandscapeDataAccess.h:32와 같은 (Raw − 32768) / 128이라 −256 ~ +256입니다. 예: Raw 33280 → 4.
         * @param[in] X 격자 X 인덱스입니다. 0 이상 mWidth 미만이어야 합니다.
         * @param[in] Y 격자 Y 인덱스입니다. 0 이상 mHeight 미만이어야 합니다.
         */
        float GetGridHeight(Int32 X, Int32 Y) const;

        /**
         * @brief 지형 로컬 XY 위치의 지형 높이(m)를 구합니다.
         * @details 칸을 대각선 (0,0)→(1,1)로 나눈 두 삼각형 중 하나의 세 꼭짓점만 섞습니다(언리얼 Chaos HeightField.cpp:921과 같음).
         *          렌더 메시(S3-3 BuildLandscapeTriangles)와 충돌면도 같은 대각선을 써야 칸 안쪽까지 높이가 일치합니다.
         * @param[in] LocalXY 지형 로컬 위치의 X, Y(격자 단위)입니다.
         * @return 로컬 높이입니다. 지형 범위 밖이거나 데이터가 비었으면 nullopt입니다.
         */
        std::optional<float> GetHeightAtLocation(const FVector2& LocalXY) const;

        /**
         * @brief 지형 로컬 XY 위치에서 바닥이 바라보는 방향(면 노멀)을 구합니다. 이동의 경사 판정용입니다.
         * @details GetHeightAtLocation과 같은 삼각형의 면 노멀이라, 삼각형 하나 안에서는 어디서나 같습니다(언리얼 Chaos HeightField.cpp:935와 같음).
         * @param[in] LocalXY 지형 로컬 위치의 X, Y(격자 단위)입니다.
         * @return 길이 1인 위쪽 노멀입니다. 지형 범위 밖이거나 데이터가 비었으면 nullopt입니다.
         */
        std::optional<FVector> GetNormalAtLocation(const FVector2& LocalXY) const;

        /**
         * @brief 격자점 (X, Y)의 정점 노멀입니다. 렌더 정점(S3-4)의 조명용입니다.
         * @details 이 점에 붙은 삼각형(안쪽 점은 6개)의 면 노멀을 더해 정규화합니다(언리얼 LandscapeEditInterface.cpp:300-307과 같음).
         *          대각선 (0,0)→(1,1) 규칙을 따르므로 대각선 이웃의 높이도 반영됩니다.
         * @param[in] X 격자 X 인덱스입니다. 0 이상 mWidth 미만이어야 합니다.
         * @param[in] Y 격자 Y 인덱스입니다. 0 이상 mHeight 미만이어야 합니다.
         * @return 길이 1인 위쪽 노멀입니다.
         */
        FVector GetGridNormal(Int32 X, Int32 Y) const;

        /**
         * @brief 지형 로컬 광선이 칸 범위 안에서 처음 닿는 삼각형을 찾습니다(언리얼 Chaos FHeightField::Raycast와 같은 칸 순회).
         * @details 광선이 지나는 칸만 가까운 순서로 방문하고(DDA, Amanatides–Woo), 칸마다 GetHeightAtLocation과 같은 대각선
         *          (0,0)→(1,1)으로 나눈 삼각형 두 개를 검사합니다. 가까운 칸부터 보므로 처음 닿은 칸에서 멈춥니다.
         *          렌더러가 뒷면을 그리지 않으므로 삼각형 밑면으로 들어오는 광선(지형 아래에서 위로)은 무시합니다.
         *          방향은 정규화하지 않아도 되며, t는 방향 길이 단위입니다. 예: 방향 = 끝점 − 시작점이면 t는 0~1입니다.
         * @param[in] LocalRay 지형 로컬 광선입니다.
         * @param[in] TimeEnter 검사를 시작할 t입니다. 보통 FBox::Intersects의 Entry입니다.
         * @param[in] TimeExit 검사를 끝낼 t입니다. 보통 FBox::Intersects의 Exit입니다.
         * @param[in] MinX 검사할 첫 칸 X입니다.
         * @param[in] MinY 검사할 첫 칸 Y입니다.
         * @param[in] MaxX 검사할 마지막 칸 X + 1입니다. 칸 수(mWidth − 1)를 넘으면 잘라 씁니다.
         * @param[in] MaxY 검사할 마지막 칸 Y + 1입니다. 칸 수(mHeight − 1)를 넘으면 잘라 씁니다.
         * @return 처음 닿은 삼각형 정보입니다. 닿지 않거나 데이터·광선이 잘못됐으면 nullopt입니다.
         */
        std::optional<FHeightmapHit> RaycastCells(const FRay& LocalRay, float TimeEnter, float TimeExit, Int32 MinX, Int32 MinY, Int32 MaxX, Int32 MaxY) const;

    public:
        /**
         * @brief X 방향 샘플 수입니다. 64n + 1이어야 합니다.
         */
        Int32 mWidth{};

        /**
         * @brief Y 방향 샘플 수입니다. 64n + 1이어야 합니다.
         */
        Int32 mHeight{};

        /**
         * @brief 행 우선 높이 샘플입니다. mRaw[Y * mWidth + X]이며 PNG 첫 줄이 Y = 0입니다.
         */
        Core::TArray<std::uint16_t> mRaw;
    };

    /**
     * @brief 격자 범위 Size × Size 샘플을 PhysX 하이트필드 샘플(부호 있는 16bit)로 바꿉니다.
     * @details 샘플 = Raw − 32768이라 로컬 높이 = 샘플 × LocalZScale입니다. 예: Raw 33280 → 512 → 4.
     *          행 r = 격자 Y, 열 c = 격자 X이므로 결과[r × Size + c] = Raw[(Y0 + r) × W + (X0 + c)]입니다.
     *          이웃 컴포넌트와 경계 샘플을 함께 가져야 그 사이에 삼각형이 생기므로, 컴포넌트 하나는 65 × 65를 담습니다.
     * @param[in] Data 지형 전체 하이트맵입니다.
     * @param[in] X0 시작 격자 X입니다.
     * @param[in] Y0 시작 격자 Y입니다.
     * @param[in] Size 한 변의 샘플 수입니다. 예: 컴포넌트는 65입니다.
     * @return 길이 Size × Size인 샘플이며, 범위가 하이트맵을 벗어나면 비어 있습니다.
     */
    Core::TArray<std::int16_t> BuildHeightFieldSamples(const FHeightmapData& Data, Int32 X0, Int32 Y0, Int32 Size);

    /**
     * @brief PNG 로더 없이 지형·내비·이동을 확인할 수 있는 129×129 사인파 테스트 하이트맵을 만듭니다.
     * @details 로컬 높이 = 4·sin(2πx/64)·cos(2πy/64). 스케일 1이면 간격 1m, 높이 −4~+4m입니다.
     *          가장 가파른 곳은 약 21°라서 45° 경사 제한 안에서 전부 걸을 수 있습니다.
     * @return 채워진 하이트맵입니다.
     */
    FHeightmapData MakeTestHeightmap();

    /**
     * @brief PNG 하이트맵을 읽어 mWidth·mHeight·mRaw를 채웁니다.
     * @details 파일 읽기는 Asset::LoadGray16Image가 맡고(이미지 읽기는 Asset 모듈 담당), 여기서는 크기가 64n + 1인지만 검사합니다.
     *          8bit나 컬러 PNG는 언리얼처럼 경고 로그를 남기고 16bit 회색으로 변환합니다.
     *          8bit는 변환해도 256단계뿐이라 계단은 그대로 남습니다.
     * @param[in] Path 읽을 PNG 파일 경로입니다.
     * @param[in,out] Data 결과를 받을 하이트맵입니다. 실패하면 바뀌지 않습니다.
     * @param[out] Error 실패 이유입니다.
     * @return 읽기에 성공하고 가로·세로가 모두 64n + 1이면 true입니다.
     */
    bool LoadHeightmapPng(const std::filesystem::path& Path, FHeightmapData& Data, Core::FString& Error);

    /**
     * @brief 헤더 없는 16bit RAW(.r16/.raw) 하이트맵을 읽어 mWidth·mHeight·mRaw를 채웁니다.
     * @details 파일에는 높이(리틀엔디언 uint16)만 줄 순서대로 들어 있어 크기 정보가 없습니다.
     *          그래서 정사각형으로 보고 한 변 = √(파일 크기 / 2)로 구합니다. 첫 줄이 격자 Y 0입니다.
     * @param[in] Path 읽을 RAW 파일 경로입니다.
     * @param[in,out] Data 결과를 받을 하이트맵입니다. 실패하면 바뀌지 않습니다.
     * @param[out] Error 실패 이유입니다.
     * @return 파일 크기가 (64n + 1)² × 2바이트이면 true입니다.
     */
    bool LoadHeightmapRaw(const std::filesystem::path& Path, FHeightmapData& Data, Core::FString& Error);
}
