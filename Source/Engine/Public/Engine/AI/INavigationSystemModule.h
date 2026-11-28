/**
 * @file INavigationSystemModule.h
 * @brief 엔진이 월드마다 내비 시스템을 만들어 달라고 부탁하는 창구입니다.
 * @ingroup Engine
 */

#pragma once

#include <memory>

namespace Engine {

    class UNavigationSystemBase;

    /**
     * @brief 내비 시스템을 만들어 주는 모듈의 인터페이스입니다.
     * @details 렌더러가 IRendererModule::AllocateScene으로 장면을 만들어 주는 것과 같은 구조입니다.
     *          Engine 모듈은 진짜(Recast)·가짜 구현 클래스를 모르고, 이 창구로만 받습니다.
     */
    class INavigationSystemModule {
    public:
        virtual ~INavigationSystemModule() = default;

        /**
         * @brief 월드 하나가 쓸 새 내비 시스템을 만듭니다.
         * @return 생성한 객체의 단독 소유권이며, 실패하면 nullptr입니다.
         */
        virtual std::unique_ptr<Engine::UNavigationSystemBase> AllocateNavigationSystem() = 0;
    };

}
