/**
 * @file FHeightmapData.cpp
 * @brief FHeightmapData의 격자 → 월드 변환, 테스트 하이트맵 생성, PNG·RAW 로드를 구현합니다.
 * @ingroup Engine
 */

#include "Engine/Landscape/FHeightmapData.h"
#include "Core/FilePath.h"
#include "Core/Log/Log.h"

#include <DirectXTex.h>
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>
#include <format>
#include <fstream>
#include <numbers>

DEFINE_LOG_CATEGORY_STATIC(LogLandscape, Log, All);

namespace Engine {

    FVector FHeightmapData::GridToWorld(Int32 X, Int32 Y) const {
        return {mOrigin.x + static_cast<float>(X) * mSpacing, mOrigin.y + static_cast<float>(Y) * mSpacing, GetGridHeight(X, Y)};
    }

    float FHeightmapData::GetGridHeight(Int32 X, Int32 Y) const {
        const std::uint16_t Raw{mRaw[static_cast<Index_t>(Y) * static_cast<Index_t>(mWidth) + static_cast<Index_t>(X)]};
        return mMinHeight + static_cast<float>(Raw) / 65535.0f * mHeightRange;
    }

    namespace {

        /** @brief 월드 위치가 들어 있는 칸 번호와 칸 안 위치(0~1)입니다. */
        struct FCellLocation {
            Int32 mX{};
            Int32 mY{};
            float mFX{};
            float mFY{};
        };

        /**
         * @brief 월드 XY가 들어 있는 칸을 찾습니다. 높이 질의와 노멀 질의가 함께 씁니다.
         * @return 지형 범위 밖이거나 데이터가 비었으면 nullopt입니다.
         */
        std::optional<FCellLocation> LocateCell(const FHeightmapData& Data, const FVector2& WorldXY) {
            if (Data.mWidth < 2 || Data.mHeight < 2 || Data.mSpacing <= 0.0f || Data.mRaw.size() != static_cast<Index_t>(Data.mWidth) * static_cast<Index_t>(Data.mHeight)) {
                return std::nullopt;
            }

            // 월드 → 격자 실수 좌표. 예: 원점 −64, 간격 1, 월드 X −53.5 → 격자 10.5
            const float GridX{(WorldXY.x - Data.mOrigin.x) / Data.mSpacing};
            const float GridY{(WorldXY.y - Data.mOrigin.y) / Data.mSpacing};
            const auto MaxX{static_cast<float>(Data.mWidth - 1)};
            const auto MaxY{static_cast<float>(Data.mHeight - 1)};

            // !(0 ≤ G ≤ Max) 꼴로 써서 NaN도 범위 밖으로 처리합니다.
            if (!(GridX >= 0.0f && GridX <= MaxX && GridY >= 0.0f && GridY <= MaxY)) {
                return std::nullopt;
            }

            // 칸 번호. 오른쪽·위 끝 경계(Grid == Max)에서는 마지막 칸으로 붙여 X + 1이 넘치지 않게 합니다.
            const Int32 X{std::min(static_cast<Int32>(GridX), Data.mWidth - 2)};
            const Int32 Y{std::min(static_cast<Int32>(GridY), Data.mHeight - 2)};

            // 칸 안 위치 0~1. 예: 10.5 → 칸 10, FX 0.5
            return FCellLocation{X, Y, GridX - static_cast<float>(X), GridY - static_cast<float>(Y)};
        }

        /**
         * @brief 기울기로 위를 향하는 면 노멀을 만듭니다.
         * @details 면이 z = 상수 + A·FX + B·FY(격자 단위)이면 월드 기울기는 A / 간격, B / 간격이고 노멀은 (−A/간격, −B/간격, 1)을 정규화한 값입니다.
         *          두 변의 외적과 같은 결과입니다. 예: A 0, B 4, 간격 1 → (0, −0.97, 0.24)
         */
        FVector MakeFaceNormal(float A, float B, float Spacing) {
            return FVector{-A / Spacing, -B / Spacing, 1.0f}.Normalized();
        }

        /** @brief 칸 (X, Y)의 오른쪽 아래 삼각형 (0,0) (1,0) (1,1)의 면 노멀입니다. 언리얼 FaceNormal1과 같은 삼각형입니다. */
        FVector LowerTriangleNormal(const FHeightmapData& Data, Int32 X, Int32 Y) {
            const float H00{Data.GetGridHeight(X, Y)};
            const float H10{Data.GetGridHeight(X + 1, Y)};
            const float H11{Data.GetGridHeight(X + 1, Y + 1)};
            return MakeFaceNormal(H10 - H00, H11 - H10, Data.mSpacing);
        }

        /** @brief 칸 (X, Y)의 왼쪽 위 삼각형 (0,0) (1,1) (0,1)의 면 노멀입니다. 언리얼 FaceNormal2와 같은 삼각형입니다. */
        FVector UpperTriangleNormal(const FHeightmapData& Data, Int32 X, Int32 Y) {
            const float H00{Data.GetGridHeight(X, Y)};
            const float H01{Data.GetGridHeight(X, Y + 1)};
            const float H11{Data.GetGridHeight(X + 1, Y + 1)};
            return MakeFaceNormal(H11 - H01, H01 - H00, Data.mSpacing);
        }
    }

    std::optional<float> FHeightmapData::GetHeightAtLocation(const FVector2& WorldXY) const {
        const std::optional<FCellLocation> Cell{LocateCell(*this, WorldXY)};

        if (!Cell) {
            return std::nullopt;
        }

        const auto [X, Y, FX, FY]{*Cell};
        const float H00{GetGridHeight(X, Y)};
        const float H10{GetGridHeight(X + 1, Y)};
        const float H01{GetGridHeight(X, Y + 1)};
        const float H11{GetGridHeight(X + 1, Y + 1)};

        // 대각선 (0,0)→(1,1) 기준으로 삼각형을 고르고, 그 평면 위의 높이를 구합니다.
        if (FX >= FY) {
            // 오른쪽 아래 삼각형 (0,0) (1,0) (1,1)
            return H00 + (H10 - H00) * FX + (H11 - H10) * FY;
        }

        // 왼쪽 위 삼각형 (0,0) (1,1) (0,1)
        return H00 + (H11 - H01) * FX + (H01 - H00) * FY;
    }

    std::optional<FVector> FHeightmapData::GetNormalAtLocation(const FVector2& WorldXY) const {
        const std::optional<FCellLocation> Cell{LocateCell(*this, WorldXY)};

        if (!Cell) {
            return std::nullopt;
        }

        // 높이 질의와 같은 삼각형의 면 노멀입니다 (언리얼 Chaos HeightField.cpp:935). 삼각형 하나 안에서는 어디서나 같습니다.
        return Cell->mFX >= Cell->mFY ? LowerTriangleNormal(*this, Cell->mX, Cell->mY) : UpperTriangleNormal(*this, Cell->mX, Cell->mY);
    }

    FVector FHeightmapData::GetGridNormal(Int32 X, Int32 Y) const {
        // 이 점에 붙은 삼각형의 면 노멀을 모두 더합니다 (언리얼 LandscapeEditInterface.cpp:300-307).
        // 점 (X, Y)를 꼭짓점으로 쓰는 칸은 최대 4개이고, 칸마다 이 점이 어느 모서리인지에 따라 붙은 삼각형이 다릅니다.
        //   칸 (X,   Y  ): 이 점 = 왼쪽 아래(00) → 두 삼각형 모두
        //   칸 (X−1, Y  ): 이 점 = 오른쪽 아래(10) → 오른쪽 아래 삼각형만
        //   칸 (X,   Y−1): 이 점 = 왼쪽 위(01)   → 왼쪽 위 삼각형만
        //   칸 (X−1, Y−1): 이 점 = 오른쪽 위(11) → 두 삼각형 모두
        // 안쪽 점은 삼각형 6개, 테두리 점은 그보다 적습니다.
        const auto HasCell{[this](Int32 CellX, Int32 CellY) { return CellX >= 0 && CellY >= 0 && CellX <= mWidth - 2 && CellY <= mHeight - 2; }};
        FVector Sum{};

        if (HasCell(X, Y)) {
            Sum += LowerTriangleNormal(*this, X, Y) + UpperTriangleNormal(*this, X, Y);
        }

        if (HasCell(X - 1, Y)) {
            Sum += LowerTriangleNormal(*this, X - 1, Y);
        }

        if (HasCell(X, Y - 1)) {
            Sum += UpperTriangleNormal(*this, X, Y - 1);
        }

        if (HasCell(X - 1, Y - 1)) {
            Sum += LowerTriangleNormal(*this, X - 1, Y - 1) + UpperTriangleNormal(*this, X - 1, Y - 1);
        }

        // 붙은 삼각형이 없으면(1×1 같은 잘못된 데이터) 평지로 둡니다.
        return Sum.Normalize() ? Sum : FVector{0.0f, 0.0f, 1.0f};
    }

    FHeightmapData MakeTestHeightmap() {
        constexpr Int32 Size{129};         // 64 × 2 + 1 → 컴포넌트 2×2
        constexpr float Amplitude{4.0f};   // 언덕 높이(m)
        constexpr float Period{64.0f};     // 언덕 하나 + 골짜기 하나의 길이(m)

        FHeightmapData Data{};
        Data.mWidth = Size;
        Data.mHeight = Size;
        Data.mSpacing = 1.0f;
        Data.mMinHeight = -Amplitude;
        Data.mHeightRange = 2.0f * Amplitude;
        Data.mOrigin = {-0.5f * static_cast<float>(Size - 1), -0.5f * static_cast<float>(Size - 1)};
        Data.mRaw.resize(static_cast<Index_t>(Size) * static_cast<Index_t>(Size));

        constexpr float TwoPi{2.0f * std::numbers::pi_v<float>};

        for (Int32 Y{}; Y < Size; ++Y) {
            for (Int32 X{}; X < Size; ++X) {
                const float Height{Amplitude * std::sin(TwoPi * static_cast<float>(X) / Period) * std::cos(TwoPi * static_cast<float>(Y) / Period)};

                // GridToWorld의 역: Raw = (높이 − 최소) / 범위 × 65535
                const float Normalized{std::clamp((Height - Data.mMinHeight) / Data.mHeightRange, 0.0f, 1.0f)};
                Data.mRaw[static_cast<Index_t>(Y) * static_cast<Index_t>(Size) + static_cast<Index_t>(X)] = static_cast<std::uint16_t>(std::lround(Normalized * 65535.0f));
            }
        }

        return Data;
    }

    namespace {

        /** @brief 한 변의 샘플 수가 컴포넌트(64칸)로 딱 나뉘는지 확인합니다. 65, 129, 513 …만 통과합니다. */
        bool IsComponentAligned(std::size_t Samples) {
            return Samples >= 65 && (Samples - 1) % 64 == 0;
        }
    }

    bool LoadHeightmapPng(const std::filesystem::path& Path, FHeightmapData& Data, Core::FString& Error) {
        const Core::FString Name{Core::FilePath::ToUtf8(Path)};

        // WIC는 COM 위에서 동작하므로 UTexture2D와 같은 방식으로 초기화하고 해제합니다.
        const HRESULT InitializeResult{CoInitializeEx(nullptr, COINIT_MULTITHREADED)};

        if (FAILED(InitializeResult) && InitializeResult != RPC_E_CHANGED_MODE) {
            Error = std::format("Cannot initialize COM to read heightmap '{}'.", Name);

            return false;
        }

        DirectX::TexMetadata Metadata{};
        DirectX::ScratchImage Loaded{};
        const HRESULT LoadResult{DirectX::LoadFromWICFile(Path.c_str(), DirectX::WIC_FLAGS_IGNORE_SRGB, &Metadata, Loaded)};

        if (SUCCEEDED(InitializeResult)) {
            CoUninitialize();
        }

        if (FAILED(LoadResult)) {
            Error = std::format("Cannot read heightmap '{}'.", Name);

            return false;
        }

        // 언리얼은 요청 해상도와 다르면 오류입니다. 우리는 컴포넌트로 나뉘는 크기인지 봅니다.
        if (!IsComponentAligned(Metadata.width) || !IsComponentAligned(Metadata.height)) {
            Error = std::format("Heightmap '{}' is {}x{}; each side must be 64n + 1 (65, 129, 257, 513, ...).", Name, Metadata.width, Metadata.height);

            return false;
        }

        const DirectX::Image* Source{Loaded.GetImage(0, 0, 0)};
        DirectX::ScratchImage Converted{};

        if (Metadata.format != DXGI_FORMAT_R16_UNORM) {
            const bool Gray{Metadata.format == DXGI_FORMAT_R8_UNORM};

            // 언리얼 LandscapeFileFormatPng.cpp:63, 73과 같이 경고만 남기고 진행합니다.
            if (!Gray) {
                MACAW_LOG(LogLandscape, Warning, "Heightmap '{}' is not grayscale. It is converted by luminance and may not match the source.", Name);
            } else {
                MACAW_LOG(LogLandscape, Warning, "Heightmap '{}' is 8-bit. Heights have only 256 steps, so the terrain will look stepped. 16-bit is preferred.", Name);
            }

            // 8bit → 16bit UNORM 변환은 값 × 257입니다 (255 → 65535). 단계 수는 늘지 않습니다.
            if (FAILED(DirectX::Convert(*Source, DXGI_FORMAT_R16_UNORM, DirectX::TEX_FILTER_DEFAULT, DirectX::TEX_THRESHOLD_DEFAULT, Converted))) {
                Error = std::format("Cannot convert heightmap '{}' to 16-bit grayscale.", Name);

                return false;
            }

            Source = Converted.GetImage(0, 0, 0);
        }

        const std::size_t Width{Metadata.width};
        const std::size_t Height{Metadata.height};
        Core::TArray<std::uint16_t> Raw(Width * Height);

        // PNG 첫 줄 = 격자 Y 0. 한 줄의 바이트 수(rowPitch)가 Width × 2보다 클 수 있어 줄마다 복사합니다.
        for (std::size_t Row{}; Row < Height; ++Row) {
            std::memcpy(Raw.data() + Row * Width, Source->pixels + Row * Source->rowPitch, Width * sizeof(std::uint16_t));
        }

        Data.mWidth = static_cast<Int32>(Width);
        Data.mHeight = static_cast<Int32>(Height);
        Data.mRaw = std::move(Raw);

        return true;
    }

    bool LoadHeightmapRaw(const std::filesystem::path& Path, FHeightmapData& Data, Core::FString& Error) {
        // 파일 바이트를 uint16에 그대로 복사하므로, 이 PC가 파일과 같은 리틀엔디언이어야 합니다 (Windows x64는 항상 그렇습니다).
        static_assert(std::endian::native == std::endian::little);

        const Core::FString Name{Core::FilePath::ToUtf8(Path)};
        std::ifstream File{Path, std::ios::binary | std::ios::ate};

        if (!File) {
            Error = std::format("Cannot open heightmap '{}'.", Name);

            return false;
        }

        const auto FileSize{static_cast<std::size_t>(File.tellg())};

        // 언리얼 LandscapeFileFormatRaw.cpp:113과 같은 검사: 0바이트이거나 홀수면 16bit가 아닙니다.
        if (FileSize == 0 || FileSize % 2 != 0) {
            Error = std::format("Heightmap '{}' has {} bytes; a 16-bit RAW file must have an even, non-zero size.", Name, FileSize);

            return false;
        }

        // 예: 33,282바이트 → 점 16,641개 → √16,641 = 129 → 129×129
        const std::size_t Samples{FileSize / 2};
        const auto Side{static_cast<std::size_t>(std::llround(std::sqrt(static_cast<double>(Samples))))};

        if (Side * Side != Samples) {
            Error = std::format("Heightmap '{}' has {} samples, which is not a square. RAW files have no header, so only square maps are supported.", Name, Samples);

            return false;
        }

        if (!IsComponentAligned(Side)) {
            Error = std::format("Heightmap '{}' is {}x{}; each side must be 64n + 1 (65, 129, 257, 513, ...).", Name, Side, Side);

            return false;
        }

        Core::TArray<std::uint16_t> Raw(Samples);
        File.seekg(0);

        // RAW에는 줄 끝 여분이 없으므로 PNG와 달리 한 번에 통째로 읽습니다.
        if (!File.read(reinterpret_cast<char*>(Raw.data()), static_cast<std::streamsize>(FileSize))) {
            Error = std::format("Cannot read heightmap '{}'.", Name);

            return false;
        }

        Data.mWidth = static_cast<Int32>(Side);
        Data.mHeight = static_cast<Int32>(Side);
        Data.mRaw = std::move(Raw);

        return true;
    }
}
