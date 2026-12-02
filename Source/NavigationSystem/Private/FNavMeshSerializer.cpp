/**
 * @file FNavMeshSerializer.cpp
 * @brief 구운 Detour 내비메시를 에셋 본문 바이트로 굽고 되돌리는 구현입니다.
 * @ingroup NavigationSystem
 */

#include "FNavMeshSerializer.h"

#include "recastnavigation/DetourAlloc.h"

#include <cmath>
#include <cstring>

namespace {

    /**
     * @brief 에셋 본문이 터무니없이 커지는 것을 막는 상한입니다.
     */
    constexpr Uint32 MaximumTileCount{65536};

    /**
     * @brief 타일 하나의 바이트 수 상한입니다.
     */
    constexpr Int32 MaximumTileDataSize{64 * 1024 * 1024};

    /**
     * @brief 빌드 설정 비교에 쓰는 허용 오차입니다.
     */
    constexpr float SettingsEpsilon{1e-6f};

    /**
     * @brief 두 설정 값이 같은 값으로 볼 만큼 가까운지 검사합니다.
     */
    bool NearlyEqual(float Left, float Right) {
        return std::fabs(Left - Right) <= SettingsEpsilon;
    }

    /**
     * @brief 바이트 배열 뒤에 임의 크기의 데이터를 이어 붙입니다.
     */
    void WriteBytes(Core::TArray<Uint8>& Bytes, const void* Data, std::size_t Size) {
        const Uint8* Begin{static_cast<const Uint8*>(Data)};

        Bytes.insert(Bytes.end(), Begin, Begin + Size);
    }

    /**
     * @brief 바이트 배열 뒤에 값 하나를 이어 붙입니다.
     */
    template <typename T>
    void WriteValue(Core::TArray<Uint8>& Bytes, const T& Value) {
        WriteBytes(Bytes, &Value, sizeof(T));
    }

    /**
     * @brief 바이트 배열을 앞에서부터 범위를 검사하며 읽습니다.
     */
    class FByteReader final {
    public:
        explicit FByteReader(const Core::TArray<Uint8>& Bytes)
            : mBytes{&Bytes} {
        }

    public:
        /**
         * @brief 아직 읽지 않은 바이트 수를 반환합니다.
         */
        std::size_t GetRemainingBytes() const {
            return mBytes->size() - mOffset;
        }

        /**
         * @brief 지정한 바이트 수만큼 읽어 옮깁니다. 남은 바이트가 모자라면 실패합니다.
         */
        bool Read(void* Value, std::size_t Size) {
            if (GetRemainingBytes() < Size) {
                return false;
            }

            std::memcpy(Value, mBytes->data() + mOffset, Size);
            mOffset += Size;

            return true;
        }

        /**
         * @brief 값 하나를 읽습니다. 남은 바이트가 모자라면 실패합니다.
         */
        template <typename T>
        bool ReadValue(T& Value) {
            return Read(&Value, sizeof(T));
        }

    private:
        const Core::TArray<Uint8>* mBytes{};
        std::size_t mOffset{};
    };

    /**
     * @brief 내비메시를 구울 때 쓴 설정을 본문에 적어 둘 지문으로 묶습니다.
     * @details 지형이 바뀐 것은 알아채지 못합니다. 그때는 에디터에서 Build Navigation을 다시 눌러야 합니다.
     */
    struct FNavMeshSettingsFingerprint {
        float mCellSize{};
        float mCellHeight{};
        float mWalkableSlopeAngle{};
        float mDefaultStepHeight{};
        float mAgentRadius{};
        float mAgentHeight{};
        float mAgentStepHeight{};
    };

    /**
     * @brief 지금 설정으로 지문을 만듭니다.
     */
    FNavMeshSettingsFingerprint MakeFingerprint(const NavigationSystem::FNavMeshBuildSettings& Settings,
        const Engine::FNavAgentProperties& Agent) {

        FNavMeshSettingsFingerprint Fingerprint{};
        Fingerprint.mCellSize = Settings.mCellSize;
        Fingerprint.mCellHeight = Settings.mCellHeight;
        Fingerprint.mWalkableSlopeAngle = Settings.mWalkableSlopeAngle;
        Fingerprint.mDefaultStepHeight = Settings.mDefaultStepHeight;
        Fingerprint.mAgentRadius = Agent.mAgentRadius;
        Fingerprint.mAgentHeight = Agent.mAgentHeight;
        Fingerprint.mAgentStepHeight = Agent.mAgentStepHeight;

        return Fingerprint;
    }

    /**
     * @brief 저장 당시 지문과 지금 지문이 같은 내비메시를 만들어 내는지 검사합니다.
     */
    bool IsSameFingerprint(const FNavMeshSettingsFingerprint& Left, const FNavMeshSettingsFingerprint& Right) {
        return NearlyEqual(Left.mCellSize, Right.mCellSize)
            && NearlyEqual(Left.mCellHeight, Right.mCellHeight)
            && NearlyEqual(Left.mWalkableSlopeAngle, Right.mWalkableSlopeAngle)
            && NearlyEqual(Left.mDefaultStepHeight, Right.mDefaultStepHeight)
            && NearlyEqual(Left.mAgentRadius, Right.mAgentRadius)
            && NearlyEqual(Left.mAgentHeight, Right.mAgentHeight)
            && NearlyEqual(Left.mAgentStepHeight, Right.mAgentStepHeight);
    }

}

bool NavigationSystem::SaveNavMeshPayload(const dtNavMesh& NavMesh,
    const NavigationSystem::FNavMeshBuildSettings& Settings,
    const Engine::FNavAgentProperties& Agent,
    Core::TArray<Uint8>& OutPayload,
    Core::FString& Error) {

    Error.clear();
    OutPayload.clear();

    const dtNavMeshParams* Params{NavMesh.getParams()};

    if (Params == nullptr) {
        Error = "Nav mesh has no params to save";

        return false;
    }

    // 저장할 타일을 먼저 골라 둡니다. 비어 있는 타일 자리는 건너뜁니다.
    Core::TArray<const dtMeshTile*> TilesToSave{};

    for (int TileIndex = 0; TileIndex < NavMesh.getMaxTiles(); ++TileIndex) {
        const dtMeshTile* Tile{NavMesh.getTile(TileIndex)};

        if (Tile == nullptr || Tile->header == nullptr || Tile->data == nullptr || Tile->dataSize <= 0) {
            continue;
        }

        TilesToSave.push_back(Tile);
    }

    if (TilesToSave.empty()) {
        Error = "Nav mesh has no built tiles to save";

        return false;
    }

    // 버전과 지문을 먼저 적습니다. 로드할 때 본문을 읽기 전에 버릴 수 있어야 합니다.
    WriteValue(OutPayload, NavMeshAssetVersion);

    const FNavMeshSettingsFingerprint Fingerprint{MakeFingerprint(Settings, Agent)};
    WriteValue(OutPayload, Fingerprint);

    WriteBytes(OutPayload, Params->orig, sizeof(Params->orig));
    WriteValue(OutPayload, Params->tileWidth);
    WriteValue(OutPayload, Params->tileHeight);
    WriteValue(OutPayload, Params->maxTiles);
    WriteValue(OutPayload, Params->maxPolys);

    WriteValue(OutPayload, static_cast<Uint32>(TilesToSave.size()));

    for (const dtMeshTile* Tile : TilesToSave) {
        const Uint64 TileRef{static_cast<Uint64>(NavMesh.getTileRef(Tile))};
        const Int32 TileDataSize{Tile->dataSize};

        WriteValue(OutPayload, TileRef);
        WriteValue(OutPayload, TileDataSize);
        WriteBytes(OutPayload, Tile->data, static_cast<std::size_t>(TileDataSize));
    }

    return true;
}

bool NavigationSystem::LoadNavMeshPayload(const Core::TArray<Uint8>& Payload,
    const NavigationSystem::FNavMeshBuildSettings& Settings,
    const Engine::FNavAgentProperties& Agent,
    dtNavMesh& OutNavMesh,
    Core::FString& Error) {

    Error.clear();

    FByteReader Reader{Payload};

    Uint32 Version{};

    if (!Reader.ReadValue(Version)) {
        Error = "Nav mesh payload is too small to hold a version";

        return false;
    }

    if (Version != NavMeshAssetVersion) {
        Error = "Nav mesh asset version " + std::to_string(Version) + " does not match "
            + std::to_string(NavMeshAssetVersion) + ", rebuild navigation";

        return false;
    }

    FNavMeshSettingsFingerprint StoredFingerprint{};

    if (!Reader.ReadValue(StoredFingerprint)) {
        Error = "Nav mesh payload is truncated in its build settings";

        return false;
    }

    // 언리얼과 같이, 구울 때와 설정이 다르면 로드하지 않고 다시 굽게 둡니다.
    if (!IsSameFingerprint(StoredFingerprint, MakeFingerprint(Settings, Agent))) {
        Error = "Nav mesh asset was built with different navigation settings, rebuild navigation";

        return false;
    }

    dtNavMeshParams Params{};

    if (!Reader.Read(Params.orig, sizeof(Params.orig))
        || !Reader.ReadValue(Params.tileWidth)
        || !Reader.ReadValue(Params.tileHeight)
        || !Reader.ReadValue(Params.maxTiles)
        || !Reader.ReadValue(Params.maxPolys)) {

        Error = "Nav mesh payload is truncated in its params";

        return false;
    }

    if (Params.maxTiles <= 0 || Params.maxPolys <= 0) {
        Error = "Nav mesh payload has invalid params";

        return false;
    }

    Uint32 TileCount{};

    if (!Reader.ReadValue(TileCount)) {
        Error = "Nav mesh payload is truncated in its tile count";

        return false;
    }

    if (TileCount == 0 || TileCount > MaximumTileCount) {
        Error = "Nav mesh payload has an invalid tile count";

        return false;
    }

    if (dtStatusFailed(OutNavMesh.init(&Params))) {
        Error = "Failed to initialize nav mesh from saved params";

        return false;
    }

    for (Uint32 TileIndex = 0; TileIndex < TileCount; ++TileIndex) {
        Uint64 TileRef{};
        Int32 TileDataSize{};

        if (!Reader.ReadValue(TileRef) || !Reader.ReadValue(TileDataSize)) {
            Error = "Nav mesh payload is truncated in a tile header";

            return false;
        }

        if (TileDataSize <= 0 || TileDataSize > MaximumTileDataSize
            || Reader.GetRemainingBytes() < static_cast<std::size_t>(TileDataSize)) {

            Error = "Nav mesh payload has an invalid tile size";

            return false;
        }

        // addTile에 DT_TILE_FREE_DATA로 넘기므로 Detour가 dtFree할 수 있는 메모리여야 합니다.
        unsigned char* TileData{static_cast<unsigned char*>(dtAlloc(static_cast<int>(TileDataSize), DT_ALLOC_PERM))};

        if (TileData == nullptr) {
            Error = "Failed to allocate memory for a nav mesh tile";

            return false;
        }

        if (!Reader.Read(TileData, static_cast<std::size_t>(TileDataSize))) {
            dtFree(TileData);
            Error = "Nav mesh payload is truncated in tile data";

            return false;
        }

        if (dtStatusFailed(OutNavMesh.addTile(TileData, TileDataSize, DT_TILE_FREE_DATA, static_cast<dtTileRef>(TileRef), nullptr))) {
            dtFree(TileData);
            Error = "Failed to add a saved tile to the nav mesh";

            return false;
        }
    }

    return true;
}
