/**
 * @file FGray16Image.h
 * @brief 이미지 파일을 16bit 회색 픽셀 배열로 읽는 함수를 선언합니다. 하이트맵 PNG 읽기에 씁니다.
 * @ingroup Asset
 */

#pragma once

#include "Core/Types.h"

#include <cstdint>
#include <filesystem>

namespace Asset {

    /**
     * @brief 16bit 회색 이미지 한 장입니다. 픽셀은 줄 순서대로이며 첫 줄이 Y = 0입니다.
     * @ingroup Asset
     */
    struct FGray16Image {
        /**
         * @brief 가로 픽셀 수입니다.
         */
        Int32 mWidth{};

        /**
         * @brief 세로 픽셀 수입니다.
         */
        Int32 mHeight{};

        /**
         * @brief mPixels[Y * mWidth + X] 순서의 0 ~ 65535 값입니다.
         */
        Core::TArray<std::uint16_t> mPixels;
    };

    /**
     * @brief 이미지 파일(PNG 등 WIC가 읽는 형식)을 16bit 회색으로 읽습니다.
     * @details 이미지 파일 읽기는 UTexture2D처럼 Asset 모듈이 맡습니다. 16bit 회색이면 그대로 쓰고,
     *          8bit나 컬러는 언리얼 LandscapeFileFormatPng.cpp:63, 73처럼 경고 로그를 남기고 16bit 회색으로 변환합니다.
     * @param[in] Path 읽을 이미지 파일 경로입니다.
     * @param[out] Image 결과 이미지입니다. 실패하면 바뀌지 않습니다.
     * @param[out] Error 실패 이유입니다.
     * @return 읽기와 변환에 성공하면 true입니다.
     */
    bool LoadGray16Image(const std::filesystem::path& Path, FGray16Image& Image, Core::FString& Error);

}
