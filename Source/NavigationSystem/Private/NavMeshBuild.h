/**
 * @file NavMeshBuild.h
 * @brief 미터를 복셀크기로 번역하도록 설정 
 * @ingroup NavigationSystem
 */

#pragma once
#include "recastnavigation/Recast.h"
#include "Engine/AI/Navigation/FNavAgentProperties.h"
#include "Core/Types.h"
#include "recastnavigation/DetourNavMesh.h"
#include "recastnavigation/DetourNavMeshBuilder.h"

namespace NavigationSystem {
    struct FNavMeshBuildSettings {
        float mCellSize = 0.2f;
        float mCellHeight = 0.1f;
        float mWalkableSlopeAngle = 44.765f;
        float mDefaultStepHeight = 0.45f;
    };

    bool BuildRcConfig(const FNavMeshBuildSettings& Settings,
        const Engine::FNavAgentProperties& Agent,
        const Core::TArray<float>& Verts,
        rcConfig& OutConfig);

    bool BuildCompactHeightfield(const rcConfig& Config,
        const Core::TArray<float>& Verts,
        const Core::TArray<Int32>& Tris,
        rcCompactHeightfield& OutCompact);

    bool BuildPolyMesh(const rcConfig& Config,
        rcCompactHeightfield& Compact,
        rcPolyMesh& OutPolyMesh,
        rcPolyMeshDetail& OutDetailMesh);

    bool BuildDetourNavMesh(const rcConfig& Config,
        rcPolyMesh& PolyMesh,
        const rcPolyMeshDetail& DetailMesh,
        dtNavMesh& OutNavMesh);
}
