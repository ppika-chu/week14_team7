/**
 * @file NavGeometry.h
 * @brief 월드에서 내비메시 빌드에 사용할 삼각형을 수집하고 OBJ로 저장합니다.
 * @ingroup Engine
 */

#pragma once

#include "Core/Types.h"

#include <filesystem>

namespace Engine {

    class UWorld;

    /**
     * @brief 현재 레벨의 LOD 0 지형과 내비에 영향을 주는 비시뮬레이션 정적 메시를 수집합니다.
     * @param[in] World 수집할 월드입니다.
     * @param[out] OutVerts Recast 월드 좌표를 x, y, z 순서로 담습니다. 정점 수는 size() / 3입니다.
     * @param[out] OutTris 세 인덱스가 삼각형 하나를 이룹니다. 두 출력은 호출할 때마다 교체됩니다.
     * @return 빈 레벨을 포함해 수집에 성공하면 true입니다. 잘못된 인덱스나 Recast 크기 한계 초과 시 두 출력을 비우고 false를 반환합니다.
     */
    bool GatherNavGeometry(const UWorld& World, Core::TArray<float>& OutVerts, Core::TArray<Int32>& OutTris);

    /**
     * @brief 월드에서 수집한 Y-up 삼각형을 RecastDemo용 OBJ 파일로 저장합니다.
     * @param[in] World 내비 지오메트리를 수집할 월드입니다.
     * @param[in] Path OBJ를 저장할 파일 경로입니다.
     * @param[out] Error 수집 또는 저장에 실패한 이유입니다.
     * @return 삼각형이 하나 이상 있고 파일 저장을 마치면 true입니다.
     */
    bool ExportNavGeometryObj(const UWorld& World, const std::filesystem::path& Path, Core::FString& Error);

}
