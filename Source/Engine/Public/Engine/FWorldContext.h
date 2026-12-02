/**
 * @file FWorldContext.h
 * @brief 하나의 월드와 엔진 식별자를 연결하는 수명 경계입니다.
 * @ingroup Engine
 */

#pragma once

#include "Core/ReflectionMacros.h"
#include "Engine/EWorldType.h"
#include "Engine/FWorldHandle.h"
#include "Engine/FEditorCameraState.h"

#include <filesystem>

namespace Engine {

    class UWorld;
    class UEngine;

    /**
     * @brief 하나의 월드와 엔진 식별자를 연결하는 수명 경계입니다.
     * @ingroup Engine
     */
    class FWorldContext {
    public:
        /**
         * @brief FWorldContext의 초기 상태와 전달받은 의존성을 구성합니다.
         */
        /**
         * @brief 지정한 용도의 월드와 영속 레벨을 생성합니다.
         * @param[in] Type 소유 월드의 편집 또는 실행 용도입니다.
         */
        explicit FWorldContext(Engine::EWorldType Type = Engine::EWorldType::Editor);

        /**
         * @brief 객체의 수명을 끝내고 소유한 리소스를 정리합니다.
         */
        ~FWorldContext();

    public:
        /**
         * @brief 현재 소속되거나 관리하는 월드의 비소유 주소를 반환합니다.
         * @return 조회한 값의 비소유 주소이며, 해당 값이 없으면 nullptr입니다.
         */
        Engine::UWorld* GetWorld() const;

        /**
         * @brief 엔진에 등록된 컨텍스트의 월드 핸들을 반환합니다.
         * @return 엔진 등록 전에는 무효인 비소유 핸들입니다.
         */
        Engine::FWorldHandle GetHandle() const;

        /**
         * @brief 장면의 편집 카메라 상태를 반환합니다.
         * @return 수정 가능한 원근 카메라 상태입니다.
         */
        Engine::FEditorCameraState& GetEditorCamera();

        /**
         * @brief 장면의 편집 카메라 상태를 반환합니다.
         * @return 읽기 전용 원근 카메라 상태입니다.
         */
        const Engine::FEditorCameraState& GetEditorCamera() const;

        /**
         * @brief 이 월드를 읽어 온 장면 파일의 경로를 반환합니다.
         * @details 장면 옆에 함께 두는 데이터(구워 둔 내비메시 등)를 찾는 데 씁니다.
         * @return 장면에서 읽어 온 월드가 아니면 빈 경로입니다.
         */
        const std::filesystem::path& GetScenePath() const;

        /**
         * @brief 이 월드를 읽어 온 장면 파일의 경로를 기록합니다.
         * @param[in] Path 장면 파일(.masset)의 경로입니다.
         */
        void SetScenePath(const std::filesystem::path& Path);

    private:
        /**
         * @brief 엔진이 월드 컨텍스트의 수명과 내부 갱신을 관리하도록 허용합니다.
         */
        friend class UEngine;

        /**
         * @brief 엔진이 발급한 식별자를 컨텍스트와 월드에 함께 반영합니다.
         * @param[in] Handle 엔진 슬롯과 발급 세대를 결합한 핸들입니다.
         */
        void SetHandle(Engine::FWorldHandle Handle);

    private:
        /**
         * @brief 컨텍스트가 소유한 월드입니다.
         */
        std::unique_ptr<Engine::UWorld> mWorld{};

        /**
         * @brief 컨텍스트와 소유 월드가 함께 사용하는 엔진 발급 식별자입니다.
         */
        Engine::FWorldHandle mHandle{};

        /**
         * @brief 장면 파일에 저장하는 원근 편집 카메라입니다.
         */
        Engine::FEditorCameraState mEditorCamera{};

        /**
         * @brief 이 월드를 읽어 온 장면 파일의 경로입니다.
         */
        std::filesystem::path mScenePath{};
    };

}
