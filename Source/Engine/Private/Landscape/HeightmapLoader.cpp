/**
 * @file HeightmapLoader.cpp
 * @brief WIC로 이미지를 디코딩하고 하이트맵 규약(16bit, 64n + 1, 회색)을 검사합니다.
 * @ingroup Engine
 */

#include "Engine/Landscape/HeightmapLoader.h"
#include "Core/FilePath.h"
#include "Core/Log/Log.h"

#include <DirectXTex.h>
#include <cstring>

namespace Engine {

    DEFINE_LOG_CATEGORY_STATIC(LogLandscape, Log, All);

    namespace {

        /**
         * @brief 칸 수가 64n + 1인지 확인합니다.
         */
        bool IsValidHeightmapExtent(std::size_t Extent) {
            return Extent >= 65 && (Extent - 1) % 64 == 0;
        }

        /**
         * @brief 한 칸의 채널 값들을 16bit로 읽습니다. 8bit 채널은 × 257로 넓힙니다.
         */
        struct FPixelReader {
            std::size_t mChannels{};
            std::size_t mBytesPerChannel{};

            std::uint16_t Read(const std::uint8_t* Pixel, std::size_t Channel) const {
                if (mBytesPerChannel == 1) {
                    return static_cast<std::uint16_t>(Pixel[Channel] * 257);
                }

                std::uint16_t Value{};
                std::memcpy(&Value, Pixel + Channel * 2, sizeof(Value));

                return Value;
            }
        };

    }

    bool LoadHeightmapFromFile(const std::filesystem::path& Path, Engine::FHeightmapData& OutData) {
        const Core::FString PathText{Core::FilePath::ToUtf8(Path)};
        DirectX::TexMetadata Metadata{};
        DirectX::ScratchImage Scratch{};

        if (FAILED(DirectX::LoadFromWICFile(Path.c_str(), DirectX::WIC_FLAGS_IGNORE_SRGB, &Metadata, Scratch))) {
            UE_LOG(LogLandscape, Error, "Heightmap load failed: cannot open or decode '{}'.", PathText);

            return false;
        }

        const DirectX::Image* Image{Scratch.GetImage(0, 0, 0)};

        if (Image == nullptr) {
            UE_LOG(LogLandscape, Error, "Heightmap load failed: '{}' has no image data.", PathText);

            return false;
        }

        if (!IsValidHeightmapExtent(Image->width) || !IsValidHeightmapExtent(Image->height)) {
            UE_LOG(LogLandscape, Error, "Heightmap load failed: '{}' is {}x{}, but width and height must be 64n + 1 (e.g. 513, 1025).", PathText, Image->width, Image->height);

            return false;
        }

        FPixelReader Reader{};

        switch (Image->format) {
        case DXGI_FORMAT_R16_UNORM:
            Reader = {1, 2};
            break;

        case DXGI_FORMAT_R8_UNORM:
            Reader = {1, 1};
            break;

        case DXGI_FORMAT_R8G8B8A8_UNORM:
        case DXGI_FORMAT_B8G8R8A8_UNORM:
        case DXGI_FORMAT_B8G8R8X8_UNORM:
            // B와 R의 위치가 달라도 R = G = B를 요구하므로 0번 채널을 읽으면 됩니다.
            Reader = {4, 1};
            break;

        case DXGI_FORMAT_R16G16B16A16_UNORM:
            Reader = {4, 2};
            break;

        default:
            UE_LOG(LogLandscape, Error, "Heightmap load failed: '{}' has unsupported pixel format {}. Use 16bit or 8bit grayscale.", PathText, static_cast<int>(Image->format));

            return false;
        }

        Engine::FHeightmapData Data{};
        Data.mWidth = static_cast<Int32>(Image->width);
        Data.mHeight = static_cast<Int32>(Image->height);
        Data.mRaw.resize(Image->width * Image->height);

        const std::size_t PixelBytes{Reader.mChannels * Reader.mBytesPerChannel};

        for (std::size_t Y{}; Y < Image->height; ++Y) {
            const std::uint8_t* Row{Image->pixels + Y * Image->rowPitch};

            for (std::size_t X{}; X < Image->width; ++X) {
                const std::uint8_t* Pixel{Row + X * PixelBytes};
                const std::uint16_t Gray{Reader.Read(Pixel, 0)};

                if (Reader.mChannels >= 3 && (Reader.Read(Pixel, 1) != Gray || Reader.Read(Pixel, 2) != Gray)) {
                    UE_LOG(LogLandscape, Error, "Heightmap load failed: '{}' is not grayscale. Pixel ({}, {}) has channels {}, {}, {}.", PathText, X, Y, Reader.Read(Pixel, 0), Reader.Read(Pixel, 1), Reader.Read(Pixel, 2));

                    return false;
                }

                Data.mRaw[Image->width * Y + X] = Gray;
            }
        }

        OutData = std::move(Data);

        return true;
    }

}
