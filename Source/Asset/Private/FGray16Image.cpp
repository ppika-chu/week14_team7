/**
 * @file FGray16Image.cpp
 * @brief 이미지 파일을 16bit 회색 픽셀 배열로 읽습니다.
 * @ingroup Asset
 */

#include "Asset/FGray16Image.h"
#include "Core/FilePath.h"
#include "Core/Log/Log.h"

#include <DirectXTex.h>
#include <cstring>
#include <format>
#include <utility>

DEFINE_LOG_CATEGORY_STATIC(LogGray16Image, Log, All);

namespace Asset {

    bool LoadGray16Image(const std::filesystem::path& Path, FGray16Image& Image, Core::FString& Error) {
        const Core::FString Name{Core::FilePath::ToUtf8(Path)};

        // WIC는 COM 위에서 동작하므로 UTexture2D와 같은 방식으로 초기화하고 해제합니다.
        const HRESULT InitializeResult{CoInitializeEx(nullptr, COINIT_MULTITHREADED)};

        if (FAILED(InitializeResult) && InitializeResult != RPC_E_CHANGED_MODE) {
            Error = std::format("Cannot initialize COM to read image '{}'.", Name);

            return false;
        }

        DirectX::TexMetadata Metadata{};
        DirectX::ScratchImage Loaded{};
        const HRESULT LoadResult{DirectX::LoadFromWICFile(Path.c_str(), DirectX::WIC_FLAGS_IGNORE_SRGB, &Metadata, Loaded)};

        if (SUCCEEDED(InitializeResult)) {
            CoUninitialize();
        }

        if (FAILED(LoadResult)) {
            Error = std::format("Cannot read image '{}'.", Name);

            return false;
        }

        const DirectX::Image* Source{Loaded.GetImage(0, 0, 0)};
        DirectX::ScratchImage Converted{};

        if (Metadata.format != DXGI_FORMAT_R16_UNORM) {
            const bool Gray{Metadata.format == DXGI_FORMAT_R8_UNORM};

            // 언리얼 LandscapeFileFormatPng.cpp:63, 73과 같이 경고만 남기고 진행합니다.
            if (!Gray) {
                MACAW_LOG(LogGray16Image, Warning, "Image '{}' is not grayscale. It is converted by luminance and may not match the source.", Name);
            } else {
                MACAW_LOG(LogGray16Image, Warning, "Image '{}' is 8-bit. Values have only 256 steps, so a heightmap will look stepped. 16-bit is preferred.", Name);
            }

            // 8bit → 16bit UNORM 변환은 값 × 257입니다 (255 → 65535). 단계 수는 늘지 않습니다.
            if (FAILED(DirectX::Convert(*Source, DXGI_FORMAT_R16_UNORM, DirectX::TEX_FILTER_DEFAULT, DirectX::TEX_THRESHOLD_DEFAULT, Converted))) {
                Error = std::format("Cannot convert image '{}' to 16-bit grayscale.", Name);

                return false;
            }

            Source = Converted.GetImage(0, 0, 0);
        }

        const std::size_t Width{Metadata.width};
        const std::size_t Height{Metadata.height};
        Core::TArray<std::uint16_t> Pixels(Width * Height);

        // 첫 줄 = Y 0. 한 줄의 바이트 수(rowPitch)가 Width × 2보다 클 수 있어 줄마다 복사합니다.
        for (std::size_t Row{}; Row < Height; ++Row) {
            std::memcpy(Pixels.data() + Row * Width, Source->pixels + Row * Source->rowPitch, Width * sizeof(std::uint16_t));
        }

        Image.mWidth = static_cast<Int32>(Width);
        Image.mHeight = static_cast<Int32>(Height);
        Image.mPixels = std::move(Pixels);

        return true;
    }

}
