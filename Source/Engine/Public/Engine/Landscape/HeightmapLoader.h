/**
 * @file HeightmapLoader.h
 * @brief 이미지 파일을 FHeightmapData로 읽는 로더입니다.
 * @ingroup Engine
 * 규약 (Day 3부터는 4명 합의 없이 수정하지 않습니다)
 * - 받는 형식: 16bit 회색(그대로), 8bit 회색(값 × 257), 8bit·16bit RGB(A) 중 모든 칸이 R = G = B인 것(R을 같은 규칙으로 변환).
 * - 가로·세로는 64n + 1이어야 합니다.
 * - 잘못된 파일은 데이터를 넣은 사람의 실수이므로 assert하지 않습니다. Error 로그를 남기고 false를 반환하며 출력 인자는 건드리지 않습니다.
 */

#pragma once

#include "Engine/Landscape/FHeightmapData.h"

#include <filesystem>

namespace Engine {

    /**
     * @brief 이미지 파일을 읽어 하이트맵 데이터로 변환합니다.
     * @param[in] Path 읽을 이미지 파일 경로입니다.
     * @param[out] OutData 성공했을 때만 채워지는 하이트맵 데이터입니다.
     * @return 성공하면 true, 실패하면 Error 로그를 남기고 false입니다.
     */
    bool LoadHeightmapFromFile(const std::filesystem::path& Path, Engine::FHeightmapData& OutData);

}
