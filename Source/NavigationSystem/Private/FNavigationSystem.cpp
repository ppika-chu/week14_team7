#include "FNavigationSystem.h"
#include <memory>
#include "Engine/AI/Navigation/NavGeometry.h"

/**
 * @file ClothingMeshUtils.cpp
 * @brief 월드마다 쓸 내비 시스템 만들기
 * @ingroup PhysicsRuntime
 */

NavigationSystem::FNavigationSystem::~FNavigationSystem()
{
	CleanUp();
}

void NavigationSystem::FNavigationSystem::InitializeForWorld(Engine::UWorld& World, Engine::ENavigationSystemRunMode Mode)
{
	mWorld = &World;
	mRunMode = Mode;
}

void NavigationSystem::FNavigationSystem::CleanUp()
{
	for (const auto& Path : mIssuedPaths) {
		const Engine::FNavPathSharedPtr Locked = Path.lock();
		if (Locked) {
			Locked->Invalidate();
		}
	}

	mIssuedPaths.clear();
	mWorld = nullptr;
	mRunMode = Engine::ENavigationSystemRunMode::Invalid;

	rcFreeCompactHeightfield(mCompact);
	mCompact = nullptr;
	mNavMeshBuilt = false;

	rcFreePolyMesh(mPolyMesh);
	mPolyMesh = nullptr;
	rcFreePolyMeshDetail(mPolyDetail);
	mPolyDetail = nullptr;

	dtFreeNavMesh(mNavMesh);
	mNavMesh = nullptr;
}

Engine::FPathFindingResult NavigationSystem::FNavigationSystem::FindPathSync
		(const Engine::FNavAgentProperties& Agent, const Engine::FPathFindingQuery& Query)
{
	// 아직 안구웠다면 아직 준비가 안된거임
	if (!mNavMeshBuilt && !BuildNavMesh(Agent)) {
		Engine::FPathFindingResult Failed{};
		Failed.mResult = Engine::ENavigationQueryResult::Error;

		return Failed;
	}

	// 출발점, 목표점, 내몸크기 입력해서 지나갈 점들의 목록 및 성공여부 출력
	Engine::FNavPathSharedPtr Path{ std::make_shared<Engine::FNavigationPath>() };
	Path->mPathPoints.push_back(Query.mStart);
	Path->mPathPoints.push_back(Query.mEnd);
	mIssuedPaths.push_back(Path);
	
	Engine::FPathFindingResult Result{};
	Result.mPath = Path;
	Result.mResult = Engine::ENavigationQueryResult::Success;

	return Result;
}

bool NavigationSystem::FNavigationSystem::BuildNavMesh(const Engine::FNavAgentProperties& Agent)
{
	if (mWorld == nullptr) return false;

	rcFreeCompactHeightfield(mCompact);
	mCompact = rcAllocCompactHeightfield();
	if (mCompact == nullptr) return false;

	rcFreePolyMesh(mPolyMesh);
	mPolyMesh = rcAllocPolyMesh();
	if (mPolyMesh == nullptr) return false;

	rcFreePolyMeshDetail(mPolyDetail);
	mPolyDetail = rcAllocPolyMeshDetail();
	if (mPolyDetail == nullptr) return false;

	dtFreeNavMesh(mNavMesh);
	mNavMesh = dtAllocNavMesh();
	if (mNavMesh == nullptr) return false;

	Core::TArray<float> Verts{};
	Core::TArray<Int32> Tris{};
	rcConfig Config{};

	if (!GatherNavGeometry(*mWorld, Verts, Tris)) return false;		// 입력 모으기(월드->삼각형덩어리)
	if (!BuildRcConfig(mBuildSettings, Agent, Verts, Config)) return false;		// m - > Recast 설정
	if (!BuildCompactHeightfield(Config, Verts, Tris, *mCompact)) return false;	// 삼각형을 복셀 규격으로 굽기
	if (!BuildPolyMesh(Config, *mCompact, *mPolyMesh, *mPolyDetail)) return false;	// 복셀을 볼록다각형으로 쪼개기
	if (!BuildDetourNavMesh(Config, *mPolyMesh, *mPolyDetail, *mNavMesh)) return false;	// Recast -> Detour 형식으로 옮기기

	mNavMeshBuilt = true;
	return true;
}