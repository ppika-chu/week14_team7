/**
 * @file SceneSerializer.cpp
 * @brief 월드, 액터와 컴포넌트의 장면 파일 직렬화를 제공합니다.
 * @ingroup Engine
 */

#include "Engine/SceneSerializer.h"
#include "Engine/FWorldSerializer.h"
#include "Engine/FWorldContext.h"
#include "Asset/FAssetFile.h"
#include "Engine/UWorld.h"
#include "Serialization/JsonArchive.h"

namespace Engine {

    /**
     * @brief 월드 컨텍스트를 JSON 장면 파일로 저장합니다.
     */
    bool Engine::FSceneSerializer::Save(const std::filesystem::path& Path, Engine::FWorldContext* Context, Core::FString& Error) {
        Serialization::FJsonArchive Archive{Core::EArchiveMode::Saving};

        Serialize(Archive, Context);

        if (Archive.HasError()) {
            Error = Archive.GetError();

            return false;
        }

        const Core::FString Payload{Archive.ToString()};

        return Asset::FAssetFile::Save(Path, Asset::EAssetType::Scene, std::span<const Uint8>{reinterpret_cast<const Uint8*>(Payload.data()), Payload.size()}, Error);
    }

    /**
     * @brief 파일을 읽고 검증한 새 월드 컨텍스트를 반환합니다.
     */
    std::unique_ptr<Engine::FWorldContext> Engine::FSceneSerializer::Load(const std::filesystem::path& Path, Core::FString& Error, Asset::FAssetManager* Assets, Engine::EWorldType Type) {
        Serialization::FJsonArchive Archive{Core::EArchiveMode::Loading};

        Core::TArray<Uint8> Payload{};

        if (!Asset::FAssetFile::Load(Path, Asset::EAssetType::Scene, Payload, Error)) {
            return nullptr;
        }

        if (!Archive.Parse(Core::FString{reinterpret_cast<const char*>(Payload.data()), Payload.size()})) {
            Error = Archive.GetError();

            return nullptr;
        }

        auto Context{std::make_unique<Engine::FWorldContext>(Type)};
        Context->GetWorld()->SetAssets(Assets);
        // 장면 옆에 둔 데이터(구워 둔 내비메시)를 나중에 찾을 수 있도록 읽어 온 경로를 남깁니다.
        Context->SetScenePath(Path);
        Serialize(Archive, Context.get());

        Error = Archive.GetError();

        return Archive.HasError() ? nullptr : std::move(Context);
    }

    /**
     * @brief 아카이브 모드에 따라 값을 읽거나 저장합니다.
     */
    void Engine::FSceneSerializer::Serialize(Core::FArchive& Archive, Engine::FWorldContext* Context) {
        Engine::FWorldSerializer::Serialize(Archive, Context);

        if (Archive.HasError() || Context == nullptr || (Archive.IsLoading() && !Archive.HasField("PerspectiveCamera"))) {
            return;
        }

        if (Archive.BeginObject("PerspectiveCamera")) {
            Context->GetEditorCamera().Serialize(Archive);
            Archive.EndObject();
        }
    }

}
