#include "NavigationSystem/FNavigationSystemModule.h"
#include "FNavigationSystem.h"
/**
 * @file ClothingMeshUtils.cpp
 * @brief 렌더 메시와 천 메시 사이의 정점 대응을 만드는 함수를 구현합니다.
 * @ingroup PhysicsRuntime
 */

std::unique_ptr<Engine::UNavigationSystemBase> NavigationSystem::FNavigationSystemModule::AllocateNavigationSystem()
{
	return std::make_unique<FNavigationSystem>();
}
