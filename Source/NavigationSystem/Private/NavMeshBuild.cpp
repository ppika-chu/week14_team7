#include "NavMeshBuild.h"

/**
 * @file NavMeshBuild.cpp
 * @brief 미터를 복셀크기로 번역하도록 설정 
 * @ingroup NavigationSystem
 */

bool NavigationSystem::BuildRcConfig(const FNavMeshBuildSettings& Settings,
    const Engine::FNavAgentProperties& Agent,
    const Core::TArray<float>& Verts,
    rcConfig& OutConfig) {

    OutConfig = {};

    if (Verts.size() == 0 || Verts.size() % 3 != 0) return false;

    OutConfig.cs = Settings.mCellSize;
    OutConfig.ch = Settings.mCellHeight;
    if (OutConfig.cs <= 0 || OutConfig.ch <= 0) return false;

    OutConfig.walkableSlopeAngle = Settings.mWalkableSlopeAngle;
    OutConfig.walkableHeight = static_cast<int> (std::ceil(Agent.mAgentHeight / OutConfig.ch));
    OutConfig.walkableRadius = static_cast<int>(std::ceil(Agent.mAgentRadius / OutConfig.cs));
    OutConfig.walkableClimb = static_cast<int>((Agent.HasStepHeightOverride()
        ? std::floor(Agent.mAgentStepHeight / OutConfig.ch) : std::floor(Settings.mDefaultStepHeight / OutConfig.ch))); // walkableClimb : 벽높이

    rcCalcBounds(Verts.data(), static_cast<int>(Verts.size() / 3), OutConfig.bmin, OutConfig.bmax); // rcCalcBounds : 지형이 어디까지인가?
    rcCalcGridSize(OutConfig.bmin, OutConfig.bmax, OutConfig.cs, &OutConfig.width, &OutConfig.height);

    OutConfig.maxEdgeLen = static_cast<int>(12.0f / OutConfig.cs);  // maxEdgeLen : 테두리가 이보다 길어지면 중간 쪼개기
    OutConfig.detailSampleDist = OutConfig.cs * 6;
    OutConfig.detailSampleMaxError = OutConfig.ch * 1;
    OutConfig.tileSize = 0;
    OutConfig.borderSize = 0;
    OutConfig.maxSimplificationError = 1.3f;
    OutConfig.minRegionArea = 64;
    OutConfig.mergeRegionArea = 400;
    OutConfig.maxVertsPerPoly = 6;

    return true;
}