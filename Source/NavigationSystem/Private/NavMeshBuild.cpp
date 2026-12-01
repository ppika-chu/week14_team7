#include "NavMeshBuild.h"
#include "Core/Log/Log.h"

/**
 * @file NavMeshBuild.cpp
 * @brief 미터를 복셀크기로 번역하도록 설정 
 * @ingroup NavigationSystem
 */

namespace {
    DEFINE_LOG_CATEGORY_STATIC(LogNavMesh, Log, All);

    /**
     * @brief Recast가 내부에서 내는 메시지를 엔진 로그로 넘깁니다.
     */
    class FNavBuildContext : public rcContext {
    protected:
        /**
         * @brief Recast의 로그 한 줄을 받아 심각도에 맞는 엔진 로그로 남깁니다.
         * @param[in] Category Recast가 매긴 심각도입니다.
         * @param[in] Message 로그 내용이며 널 종료가 보장되지 않습니다.
         * @param[in] Length Message의 길이입니다.
         */
        void doLog(const rcLogCategory Category, const char* Message, const int Length) override {
            const Core::FString Text{ Message, static_cast<std::size_t>(Length) };

            if (Category == RC_LOG_ERROR) {
                MACAW_LOG(LogNavMesh, Error, "Recast: {}", Text);
            }
            else if (Category == RC_LOG_WARNING) {
                MACAW_LOG(LogNavMesh, Warning, "Recast: {}", Text);
            }
            else {
                MACAW_LOG(LogNavMesh, Log, "Recast: {}", Text);
            }
        }
    };
}

bool NavigationSystem::BuildRcConfig(const FNavMeshBuildSettings& Settings,
    const Engine::FNavAgentProperties& Agent,
    const Core::TArray<float>& Verts,
    rcConfig& OutConfig) {

    //  m - > Recast 설정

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

bool NavigationSystem::BuildCompactHeightfield(const rcConfig& Config,
    const Core::TArray<float>& Verts,
    const Core::TArray<Int32>& Tris,
    rcCompactHeightfield& OutCompact) {

    // 삼각형을 복셸 규격으로 굽기

    if (Verts.size() == 0 || Verts.size() % 3 != 0) return false;
    if (Tris.size() == 0 || Tris.size() % 3 != 0) return false;

    std::unique_ptr<rcHeightfield, decltype(&rcFreeHeightField)> Heightfield{ rcAllocHeightfield(), &rcFreeHeightField };

    if (Heightfield == nullptr) {
        return false;
    }

    FNavBuildContext Context{};

    // 1. 높이 필드 제작
    if (!rcCreateHeightfield(&Context, *Heightfield, Config.width, Config.height,
        Config.bmin, Config.bmax, Config.cs, Config.ch)) {
        return false;
    }

    // 2. 삼각형 배열 제작
    Core::TArray<unsigned char> Areas(Tris.size() / 3, 0);
    const int VertCount{ static_cast<int>(Verts.size() / 3) };
    const int TriCount{ static_cast<int>(Tris.size() / 3) };


    // 3. 경사 판정
    rcMarkWalkableTriangles(&Context, Config.walkableSlopeAngle, Verts.data(),
        VertCount, Tris.data(), TriCount, Areas.data());



    // 4. 복셀화
    if (!rcRasterizeTriangles(&Context, Verts.data(), VertCount,
        Tris.data(), Areas.data(), TriCount,
        *Heightfield, Config.walkableClimb)) {
        return false;
    }


    // 5. 필터(낮은턱, 절벽끝, 낮은 천장)
    rcFilterLowHangingWalkableObstacles(&Context, Config.walkableClimb, *Heightfield);
    rcFilterLedgeSpans(&Context, Config.walkableHeight, Config.walkableClimb, *Heightfield);
    rcFilterWalkableLowHeightSpans(&Context, Config.walkableHeight, *Heightfield);


    // 6. 압축 (rcHeightfield -> rcCompactHeightfield)
    if (!rcBuildCompactHeightfield(&Context, Config.walkableHeight,
        Config.walkableClimb, *Heightfield, OutCompact)) {
        return false;
    }


    return true;
}

bool NavigationSystem::BuildPolyMesh(const rcConfig& Config,
    rcCompactHeightfield& Compact,
    rcPolyMesh& OutPolyMesh,
    rcPolyMeshDetail& OutDetailMesh) {

    // 거리장 -> Watershed -> 윤곽 -> rcPolyMesh, 디테일 메시 변환 함수 

    FNavBuildContext Context{};
    std::unique_ptr<rcContourSet, decltype(&rcFreeContourSet)> ContourSet{ rcAllocContourSet(), &rcFreeContourSet };

    if (ContourSet == nullptr) {
        return false;
    }

    // 벽에서 깎기
    if (!rcErodeWalkableArea(&Context, Config.walkableRadius, Compact)) return false;
    
    // 거리장
    if (!rcBuildDistanceField(&Context, Compact)) return false;

    // Watershed 구역
    if (!rcBuildRegions(&Context, Compact, Config.borderSize, Config.minRegionArea, Config.mergeRegionArea)) return false;

    // 윤곽
    if (!rcBuildContours(&Context, Compact, Config.maxSimplificationError, Config.maxEdgeLen, *ContourSet)) return false;

    // 다각형
    if (!rcBuildPolyMesh(&Context, *ContourSet, Config.maxVertsPerPoly, OutPolyMesh)) return false;

    // 디테일 메시
    if (!rcBuildPolyMeshDetail(&Context, OutPolyMesh, Compact, Config.detailSampleDist, Config.detailSampleMaxError, OutDetailMesh)) return false;

    return true;
}

bool NavigationSystem::BuildDetourNavMesh(const rcConfig& Config,
    rcPolyMesh& PolyMesh,
    const rcPolyMeshDetail& DetailMesh,
    dtNavMesh& OutNavMesh) {

    // Recast → Detour 로 변환하기

    // 1. 플래그 채우기
    for (int i = 0; i < PolyMesh.npolys; ++i) {
        PolyMesh.flags[i] = 1;
    }

    // 2. dtNavMeshCreateParmas 채우기
    dtNavMeshCreateParams Params = {};
    // 다각형
    Params.verts = PolyMesh.verts;
    Params.vertCount = PolyMesh.nverts;
    Params.polys = PolyMesh.polys;
    Params.polyFlags = PolyMesh.flags;
    Params.polyAreas = PolyMesh.areas;
    Params.polyCount = PolyMesh.npolys;
    Params.nvp = PolyMesh.nvp;


    // 디테일
    Params.detailMeshes = DetailMesh.meshes;
    Params.detailVerts = DetailMesh.verts;
    Params.detailVertsCount = DetailMesh.nverts;
    Params.detailTris = DetailMesh.tris;
    Params.detailTriCount = DetailMesh.ntris;

    // 타일좌표
    rcVcopy(Params.bmin, PolyMesh.bmin);
    rcVcopy(Params.bmax, PolyMesh.bmax);
    Params.cs = PolyMesh.cs;
    Params.ch = PolyMesh.ch;
    Params.buildBvTree = true;

    // 에이전트 치수 (미터로 되돌리기)
    Params.walkableHeight = Config.walkableHeight * Config.ch;
    Params.walkableRadius = Config.walkableRadius * Config.cs;
    Params.walkableClimb = Config.walkableClimb * Config.ch;



    // 3. 바이트 덩어리 만들기
    unsigned char* Data{};
    int DataSize{};

    if (!dtCreateNavMeshData(&Params, &Data, &DataSize)) {
        return false;
    }

    // 4. 꽂기 
    const dtStatus Status{ OutNavMesh.init(Data, DataSize, DT_TILE_FREE_DATA) };

    if (dtStatusFailed(Status)) {
        dtFree(Data);

        return false;
    }

    return true;

}