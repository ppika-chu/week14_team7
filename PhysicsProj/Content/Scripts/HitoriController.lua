-- 히토리 조작 스크립트입니다. 걷기와 운전을 한 스크립트가 맡습니다.
--   걷기: W/A/S/D 이동, 마우스로 카메라 회전
--   E    : 차 가까이(3.5m 안)에서 누르면 탑승, 운전 중에 누르면 차 왼쪽으로 하차
--   운전: W/S 가속·후진, A/D 조향, Space 제동, R 차 바로 세우기
--   낙하: 차가 자유 낙하하면 히토리가 래그돌로 튕겨 나가고 안전벨트 문구가 뜹니다. 문구가 뜬 뒤 R로 다시 시작.
-- 엔진에 액터 붙이기(Attach)가 없어서, 탑승하면 걷는 히토리를 숨기고 차 안의 DriverMesh(운전 포즈 히토리)를 보여 줍니다.
-- 머리카락은 두 메시 모두 AG_Hitori의 Rigid Body 노드가 흔듭니다(차가 달리면 공기 저항으로 뒤로 날립니다).

local Settings = {
    EnterDistance = 3.5,    -- 탑승 가능 거리(m)
    ExitSide = 2.2,         -- 하차 위치: 차 중심에서 왼쪽으로(m)
    WalkAnimSpeed = 1.3,    -- 걷기 애니메이션이 원래 속도로 재생될 때의 이동 속력(m/s)
    TurnSpeed = 10.0,
    LookSensitivity = 0.003,
    WalkCameraDistance = 3.5,
    SteerSpeed = 3.0,
    CarCameraDistance = 7.5,
    CarCameraHeight = 2.6,
    CarCameraPitch = -12.0,
    CarCameraFollow = 4.0,
    ParkHeight = 40.0,      -- 운전 중 걷는 캡슐을 치워 두는 높이(차 위, m)
    FallAccel = -6.0,       -- 이보다 아래로 가속하면(중력 -9.8에 가까우면) 공중으로 봅니다(m/s²)
    FallSpeed = -4.0,       -- 그리고 이보다 빨리 떨어질 때(m/s)
    FallTime = 0.25,        -- 위 상태가 이만큼(초) 이어지면 낙하로 판정
    FallSpeedLimit = -15.0, -- 이보다 빨리 떨어지면 바로 낙하
    EjectHeight = 1.1,      -- 래그돌을 좌석에서 이만큼 띄워 시작(차체 상자와 겹치지 않게, m)
    EjectUp = 3.0,          -- 튕겨 나갈 때 더하는 위쪽 속도(m/s)
    TextDelay = 1.5,        -- 래그돌 뒤 문구가 뜨기까지(초)
    OrbitDistance = 7.0,
    OrbitHeight = 3.0,
    OrbitSpeed = 0.25,      -- 시네마틱 카메라가 도는 속도(rad/s)
}

-- 래그돌 에셋(Hitori_Ragdoll)의 바디가 붙은 뼈. 튕겨 나갈 때 전부 같은 속도를 줍니다.
local RagdollBones = { "Hips", "Spine", "Chest", "Head", "Arm.L", "Arm.R", "Elbow.L", "Elbow.R",
                       "Leg.L", "Leg.R", "Knee.L", "Knee.R", "Ankle.L", "Ankle.R" }
-- 차 루트(차체 상자 중심) 기준 운전석 히토리 메시 원점(맵의 DriverMesh 위치와 같음)
local SeatOffset = Vector.new(-0.13, -0.35, -0.6)

local WheelBones = { "Wheel_FL", "Wheel_FR", "Wheel_RL", "Wheel_RR" }
local UnitY = Vector.new(0, 1, 0)
local UnitZ = Vector.new(0, 0, 1)
local Back = Vector.new(-1, 0, 0)
local Down = Vector.new(0, 0, -1)

local State = {
    mDriving = false,
    mYaw = 0,
    mPitch = -0.2,
    mFacing = 0,
    mSteer = 0,
    mCameraYaw = 0,
    mCrashed = false,
}

local function Clamp(Value, Minimum, Maximum)
    return math.max(Minimum, math.min(Value, Maximum))
end

local function WrapAngle(Angle)
    return (Angle + math.pi) % (2 * math.pi) - math.pi
end

local function WrapDegrees(Angle)
    return (Angle + 180) % 360 - 180
end

local function Axis(Positive, Negative)
    return (Input.IsDown(Positive) and 1 or 0) - (Input.IsDown(Negative) and 1 or 0)
end

local function Flat(V)
    return Vector.new(V.x, V.y, 0)
end

-- ---------------------------------------------------------------- 탑승·하차
local function EnterCar()
    State.mDriving = true
    State.mMesh:SetHiddenInGame(true)
    State.mDriver:SetHiddenInGame(false)
    State.mSteer = 0
    State.mCameraYaw = State.mCar:GetActorTransform():GetRotator().Yaw
    -- 걷는 메시도 운전 포즈로 바꿔 둡니다. 낙하하면 이 메시가 운전 포즈 그대로 래그돌이 됩니다.
    State.mMesh:SetAnimGraphBool("IsDriving", true)
    State.mLastCarZ = nil
    State.mFallTimer = 0
end

local function ExitCar()
    local Car = State.mCar:GetActorTransform()
    local Yaw = math.rad(Car:GetRotator().Yaw)
    local Left = Vector.new(math.sin(Yaw), -math.cos(Yaw), 0)

    -- 하차 지점 위 3m에서 아래로 쏴서 지면을 찾고, 캡슐 중심(발 위 0.8m)을 그 위에 놓습니다.
    local Above = Car.Location + Left * Settings.ExitSide + UnitZ * 3
    local Hit = World.Raycast(Above, Down, Actor)
    local Ground = Hit.IsHit and (Above.z - Hit.Distance) or (Car.Location.z - 0.6)
    Actor:SetActorLocation(Vector.new(Above.x, Above.y, Ground + 0.82), false)
    State.mMovement:StopMovementImmediately()

    State.mDriving = false
    State.mMesh:SetHiddenInGame(false)
    State.mDriver:SetHiddenInGame(true)
    State.mMesh:SetAnimGraphBool("IsDriving", false)
    State.mFacing = Yaw
    State.mYaw = Yaw
    State.mVehicle:SetDriveInput(0, 1, 0)
end

-- ---------------------------------------------------------------- 걷기
local function Walk(Step)
    local Forward = Vector.new(math.cos(State.mYaw), math.sin(State.mYaw), 0)
    local Right = Vector.new(-Forward.y, Forward.x, 0)
    local Direction = Forward * Axis(Key.W, Key.S) + Right * Axis(Key.D, Key.A)
    if Direction:LengthSquared() > 1 then
        Direction = Direction:Normalized()
    end
    Actor:AddMovementInput(Direction)

    if Direction:LengthSquared() > 0.0001 then
        local Turn = WrapAngle(math.atan2(Direction.y, Direction.x) - State.mFacing)
        local MaxTurn = Settings.TurnSpeed * Step
        State.mFacing = WrapAngle(State.mFacing + Clamp(Turn, -MaxTurn, MaxTurn))
    end

    local Player = Actor:GetActorTransform()
    Player.Rotation = Quat.new(UnitZ, State.mFacing)
    Actor:SetActorTransform(Player)

    -- 정지 애니메이션이 없어서 걷기 재생 속도를 이동 속력에 맞춥니다(멈추면 0 → 걷던 포즈 그대로 멈춤).
    local Speed = Flat(State.mMovement:GetVelocity()):Length()
    State.mMesh:SetAnimGraphFloat("WalkRate", Clamp(Speed / Settings.WalkAnimSpeed, 0, 1.6))

    if State.mCar and Input.WasPressed(Key.E) and Flat(State.mCar:GetActorLocation() - Actor:GetActorLocation()):Length() < Settings.EnterDistance then
        EnterCar()
    end
end

local function WalkCamera()
    local Rotation = (Quat.new(UnitZ, State.mYaw) * Quat.new(UnitY, -State.mPitch)):Normalized()
    local Target = Actor:GetActorLocation() + UnitZ * 0.5
    local Direction = Rotation:RotateVector(Back)
    local Obstacle = World.Raycast(Target, Direction, Actor)
    local Distance = Obstacle.IsHit and Clamp(Obstacle.Distance - 0.2, 0.2, Settings.WalkCameraDistance) or Settings.WalkCameraDistance

    local Camera = State.mCamera:GetActorTransform()
    Camera.Location = Target + Direction * Distance
    Camera.Rotation = Rotation
    State.mCamera:SetActorTransform(Camera)
end

-- ---------------------------------------------------------------- 낙하 → 래그돌
local function Crash()
    State.mCrashed = true
    State.mCrashTime = 0

    local Car = State.mCar:GetActorTransform()
    local Yaw = math.rad(Car:GetRotator().Yaw)
    -- 1) 걷는 캡슐을 운전석 위로 옮겨 메시를 DriverMesh 자리(+ 위로 EjectHeight)에 놓습니다. 차의 피치·롤은 무시합니다.
    local Seat = Car.Location + Car.Rotation:RotateVector(SeatOffset) + UnitZ * Settings.EjectHeight
    local Player = Actor:GetActorTransform()
    Player.Location = Seat + UnitZ * 0.8
    Player.Rotation = Quat.new(UnitZ, Yaw)
    Actor:SetActorTransform(Player)

    State.mDriver:SetHiddenInGame(true)
    State.mMesh:SetHiddenInGame(false)

    -- 2) 물리 바디를 만들고(지금 포즈 그대로, 키네마틱) 전부 시뮬레이션으로 바꿉니다 = 래그돌.
    State.mMesh:SetSkeletalCollisionEnabled(true)
    State.mMesh:SetAllBodiesBelowSimulatePhysics("Hips", true)

    -- 3) 차가 움직이던 속도 그대로 + 위로 조금 던집니다(안전벨트가 없으니 몸이 차 밖으로 나감).
    local Launch = (State.mCarVelocity or Vector.new(0, 0, 0)) + UnitZ * Settings.EjectUp
    for _, Bone in ipairs(RagdollBones) do
        State.mMesh:AddImpulseToBody(Bone, Launch, true)
    end

    -- 4) 캡슐은 바로 멀리 치웁니다(래그돌과 같은 물리 단계에 겹치지 않도록). 이후 매 프레임 그 자리에 둡니다.
    State.mPark = Seat + UnitZ * 60
    Actor:SetActorLocation(State.mPark, false)
    State.mMovement:StopMovementImmediately()

    State.mVehicle:SetDriveInput(0, 0, 0)
    State.mOrbit = Yaw + math.pi * 0.75
    State.mFocus = Seat
end

-- 차 높이의 변화로 세로 속도와 가속도를 구해 "자유 낙하"인지 봅니다(바퀴가 땅에 닿았는지 묻는 함수가 없음).
local function DetectFall(DeltaTime)
    if DeltaTime <= 0 then
        return false
    end
    local Location = State.mCar:GetActorLocation()
    if State.mLastCarZ == nil then
        State.mLastCarZ = Location.z
        State.mLastCarLocation = Location
        State.mVz = 0
        State.mAz = 0
        return false
    end

    local RawVz = (Location.z - State.mLastCarZ) / DeltaTime
    local NewVz = State.mVz + (RawVz - State.mVz) * Clamp(DeltaTime / 0.08, 0, 1)
    local RawAz = (NewVz - State.mVz) / DeltaTime
    State.mAz = State.mAz + (RawAz - State.mAz) * Clamp(DeltaTime / 0.15, 0, 1)
    State.mVz = NewVz
    State.mCarVelocity = (Location - State.mLastCarLocation) * (1 / DeltaTime)
    State.mLastCarZ = Location.z
    State.mLastCarLocation = Location

    if State.mVz < Settings.FallSpeed and State.mAz < Settings.FallAccel then
        State.mFallTimer = State.mFallTimer + DeltaTime
    else
        State.mFallTimer = 0
    end
    return State.mFallTimer > Settings.FallTime or State.mVz < Settings.FallSpeedLimit
end

local function CrashUpdate(Step)
    State.mCrashTime = State.mCrashTime + Step
    Actor:SetActorLocation(State.mPark, false)
    State.mMovement:StopMovementImmediately()

    -- 카메라: 히토리 골반을 부드럽게 따라가며 천천히 돕니다.
    local Hips = State.mMesh:GetBoneWorldLocation("Hips")
    if Hips then
        State.mFocus = State.mFocus + (Hips - State.mFocus) * Clamp(Step * 3, 0, 1)
    end
    State.mOrbit = State.mOrbit + Settings.OrbitSpeed * Step
    local Eye = State.mFocus + Vector.new(math.cos(State.mOrbit), math.sin(State.mOrbit), 0) * Settings.OrbitDistance + UnitZ * Settings.OrbitHeight
    local Look = State.mFocus - Eye
    local Yaw = math.deg(math.atan2(Look.y, Look.x))
    local Pitch = math.deg(math.atan2(Look.z, Flat(Look):Length()))

    local Camera = State.mCamera:GetActorTransform()
    Camera.Location = Eye
    Camera:SetRotator(Rotator.new(Pitch, Yaw, 0))
    State.mCamera:SetActorTransform(Camera)

    if State.mCrashTime > Settings.TextDelay and not State.mTextShown then
        State.mTextShown = true
        for _, Line in ipairs(State.mLines) do
            Line:SetHiddenInGame(false)
        end
    end

    if State.mTextShown and Input.WasPressed(Key.R) then
        World.OpenScene("Maps/3_HitoriDrive.masset")
    end
end

-- ---------------------------------------------------------------- 운전
local function Drive(Step, DeltaTime)
    local Forward = Axis(Key.W, Key.S)
    local Brake = Input.IsDown(Key.Space) and 1 or 0
    local Delta = Clamp(Axis(Key.D, Key.A) - State.mSteer, -Settings.SteerSpeed * Step, Settings.SteerSpeed * Step)
    State.mSteer = State.mSteer + Delta
    State.mVehicle:SetDriveInput(Forward, Brake, State.mSteer)

    local Car = State.mCar:GetActorTransform()

    -- 뒤집히거나 끼었을 때: 방향(요)만 남기고 1m 띄워 바로 세웁니다.
    if Input.WasPressed(Key.R) then
        local Upright = State.mCar:GetActorTransform()
        Upright.Location = Car.Location + UnitZ * 1.0
        Upright:SetRotator(Rotator.new(0, Car:GetRotator().Yaw, 0))
        State.mCar:SetActorTransform(Upright)
        State.mVehicle:ResetDrive()
        State.mSteer = 0
    end

    -- 운전하는 동안 걷는 캡슐은 차 위로 띄워 두고 매 프레임 멈춥니다(Lua에 캡슐 충돌을 끄는 함수가 없어 차와 부딪히지 않게).
    Actor:SetActorLocation(Car.Location + UnitZ * Settings.ParkHeight, false)
    State.mMovement:StopMovementImmediately()

    if DetectFall(DeltaTime) then
        Crash()
        return
    end

    if Input.WasPressed(Key.E) then
        ExitCar()
    end
end

local function DriveCamera(Step)
    local Car = State.mCar:GetActorTransform()
    local Blend = Clamp(Settings.CarCameraFollow * Step, 0, 1)
    State.mCameraYaw = State.mCameraYaw + WrapDegrees(Car:GetRotator().Yaw - State.mCameraYaw) * Blend

    local Radians = math.rad(State.mCameraYaw)
    local Behind = Vector.new(-math.cos(Radians), -math.sin(Radians), 0)

    local Camera = State.mCamera:GetActorTransform()
    Camera.Location = Car.Location + Behind * Settings.CarCameraDistance + UnitZ * Settings.CarCameraHeight
    Camera:SetRotator(Rotator.new(Settings.CarCameraPitch, State.mCameraYaw, 0))
    State.mCamera:SetActorTransform(Camera)
end

-- ---------------------------------------------------------------- 진입점
function BeginPlay()
    State.mMesh = assert(Actor:GetComponentByName("SkeletalMeshComponent"), "Hitori needs a skeletal mesh.")
    State.mMovement = assert(Actor:GetComponentByClass("UCharacterMovementComponent"), "Hitori needs CharacterMovement.")
    State.mCamera = assert(World.FindActor("Follow Camera"), "The follow camera is missing.")
    assert(World.SetActiveCamera(State.mCamera), "The follow camera needs a camera component.")

    State.mFacing = math.rad(Actor:GetActorTransform():GetRotator().Yaw)
    State.mYaw = State.mFacing

    -- 차 쪽은 assert를 쓰지 않습니다. BeginPlay에서 오류가 나면 엔진이 Tick을 다시 부르지 않아 걷기까지 멈추기 때문입니다.
    State.mCar = World.FindActor("Hitori Car")
    local Vehicle = State.mCar and State.mCar:GetComponentByName("VehicleMovement")
    local Driver = State.mCar and State.mCar:GetComponentByName("DriverMesh")
    local CarMesh = State.mCar and State.mCar:GetComponentByName("CarMesh")
    if not (Vehicle and Driver and CarMesh) then
        print("[Hitori] Hitori Car(VehicleMovement, DriverMesh, CarMesh)가 없어 걷기만 합니다.")
        State.mCar = nil
    else
        State.mVehicle = Vehicle
        State.mDriver = Driver
        -- 차량 이동이 바퀴 본을 서스펜션·조향·굴림에 맞춰 돌리도록 메시와 본을 연결합니다(바퀴 번호는 0부터).
        -- 차 메시를 아직 import하지 않았으면 본이 없어 실패하지만, 물리 바퀴는 WheelSettings로 그대로 굴러갑니다.
        if State.mVehicle:SetWheelSkeletalMesh(CarMesh) then
            for Index, Bone in ipairs(WheelBones) do
                if not State.mVehicle:SetWheelBone(Index - 1, Bone) then
                    print("[Hitori] 바퀴 본을 찾지 못했습니다: " .. Bone)
                end
            end
        end
        State.mDriver:SetAnimGraphBool("IsDriving", true)
        State.mDriver:SetHiddenInGame(true)
        State.mVehicle:SetDriveInput(0, 1, 0)
    end

    -- 카메라 앞에 붙은 안전벨트 문구 두 줄(처음엔 숨김)
    State.mLines = {}
    for _, Name in ipairs({ "SafetyLine1", "SafetyLine2" }) do
        local Line = State.mCamera:GetComponentByName(Name)
        if Line then
            Line:SetHiddenInGame(true)
            table.insert(State.mLines, Line)
        end
    end

    WalkCamera()
end

function Tick(DeltaTime)
    local Step = Clamp(DeltaTime, 0, 0.05)
    local MouseX, MouseY = Input.GetMouseDelta()
    State.mYaw = WrapAngle(State.mYaw + MouseX * Settings.LookSensitivity)
    State.mPitch = Clamp(State.mPitch - MouseY * Settings.LookSensitivity, -1.15, 0.9)

    if State.mCrashed then
        CrashUpdate(Step)
        return
    end

    if State.mDriving then
        Drive(Step, DeltaTime)
        if State.mCrashed then
            return
        end
    else
        Walk(Step)
    end

    if State.mDriving then
        DriveCamera(Step)
    else
        WalkCamera()
    end
end
