-- 차량 시연용 컨트롤러입니다. 물리는 같은 액터의 VehicleMovement(4W, PhysX 차량)가 계산하고,
-- 이 스크립트는 키 입력을 가속·제동·조향 값으로 바꿔 넘기고 추적 카메라만 움직입니다.
--   W / S : 가속 / 후진(멈춘 뒤 S를 누르면 후진 기어)
--   A / D : 조향
--   Space : 제동
--   R     : 시작 위치로 되돌리기(지형 밖으로 떨어져도 자동으로 되돌아옵니다)

local Settings = {
    SteerSpeed = 3.0,       -- 조향 입력이 1까지 차오르는 속도(1/s)
    CameraDistance = 8.0,   -- 차 뒤 거리(m)
    CameraHeight = 3.0,     -- 차 위 높이(m)
    CameraPitch = -14.0,    -- 내려다보는 각도(도)
    CameraFollow = 4.0,     -- 카메라 방향이 차 방향을 따라가는 속도(1/s)
    FallResetDepth = 20.0,  -- 시작 높이보다 이만큼(m) 아래로 떨어지면 시작 위치로 되돌립니다
}

local WheelBones = { "Wheel_FL", "Wheel_FR", "Wheel_RL", "Wheel_RR" }
local UnitZ = Vector.new(0, 0, 1)

local State = {
    mSteer = 0,
    mCameraYaw = 0,
}

local function Clamp(Value, Minimum, Maximum)
    return math.max(Minimum, math.min(Value, Maximum))
end

local function WrapDegrees(Angle)
    return (Angle + 180) % 360 - 180
end

local function Axis(Positive, Negative)
    return (Input.IsDown(Positive) and 1 or 0) - (Input.IsDown(Negative) and 1 or 0)
end

local function ResetCar()
    Actor:SetActorTransform(State.mSpawn)
    State.mMovement:ResetDrive()
    State.mSteer = 0
    State.mCameraYaw = State.mSpawn:GetRotator().Yaw
end

local function UpdateDrive(Step)
    local Forward = Axis(Key.W, Key.S)
    local Brake = Input.IsDown(Key.Space) and 1 or 0
    local SteerTarget = Axis(Key.D, Key.A)

    -- 키보드는 0/1뿐이라 조향을 천천히 채워 바퀴가 순간적으로 꺾이지 않게 합니다.
    local Delta = Clamp(SteerTarget - State.mSteer, -Settings.SteerSpeed * Step, Settings.SteerSpeed * Step)
    State.mSteer = State.mSteer + Delta

    -- 가속 음수는 엔진에 후진을 요청합니다(UVehicleMovementComponent::SetDriveInput).
    State.mMovement:SetDriveInput(Forward, Brake, State.mSteer)
end

local function UpdateCamera(Step)
    local Car = Actor:GetActorTransform()
    local CarYaw = Car:GetRotator().Yaw

    -- 차체의 기울기(피치·롤)는 무시하고 방향(요)만 부드럽게 따라갑니다. 언덕에서 화면이 흔들리지 않습니다.
    local Blend = Clamp(Settings.CameraFollow * Step, 0, 1)
    State.mCameraYaw = State.mCameraYaw + WrapDegrees(CarYaw - State.mCameraYaw) * Blend

    local Radians = math.rad(State.mCameraYaw)
    local Back = Vector.new(-math.cos(Radians), -math.sin(Radians), 0)

    local Camera = State.mCamera:GetActorTransform()
    Camera.Location = Car.Location + Back * Settings.CameraDistance + UnitZ * Settings.CameraHeight
    Camera:SetRotator(Rotator.new(Settings.CameraPitch, State.mCameraYaw, 0))
    State.mCamera:SetActorTransform(Camera)
end

function BeginPlay()
    State.mMovement = assert(Actor:GetComponentByName("VehicleMovement"), "The car needs a VehicleMovement component.")
    State.mMesh = assert(Actor:GetComponentByName("CarMesh"), "The car needs a CarMesh component.")
    State.mCamera = assert(World.FindActor("Chase Camera"), "The chase camera is missing.")
    assert(World.SetActiveCamera(State.mCamera), "The chase camera needs a camera component.")

    -- 차량 이동이 바퀴 본을 서스펜션·조향·굴림에 맞춰 돌리도록 메시와 본을 연결합니다(바퀴 번호는 0부터).
    assert(State.mMovement:SetWheelSkeletalMesh(State.mMesh), "The car mesh must have collision disabled.")
    for Index, Bone in ipairs(WheelBones) do
        assert(State.mMovement:SetWheelBone(Index - 1, Bone), "Missing wheel bone: " .. Bone)
    end

    State.mSpawn = Actor:GetActorTransform()
    State.mCameraYaw = State.mSpawn:GetRotator().Yaw
    UpdateCamera(0)
end

function Tick(DeltaTime)
    local Step = Clamp(DeltaTime, 0, 0.05)

    -- 지형 가장자리를 넘어 떨어지면(지형 최저 높이 -4m보다 한참 아래) 자동으로 되돌립니다.
    local Fallen = Actor:GetActorLocation().z < State.mSpawn.Location.z - Settings.FallResetDepth
    if Input.WasPressed(Key.R) or Fallen then
        ResetCar()
    end

    UpdateDrive(Step)
    UpdateCamera(Step)
end
