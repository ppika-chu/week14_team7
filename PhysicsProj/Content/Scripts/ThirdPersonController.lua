local State = {
    mAlternatePunch = false,
    mAlternateHit = false,
}

-- 가속·제동·중력·점프 높이·턱 높이·경사 한계는 캐릭터의 CharacterMovement 컴포넌트 설정을 씁니다.
-- 보통 걷기 속력은 CharacterMovement의 Max Walk Speed(시작할 때 읽음)이고, 아래 배율을 곱해 상태별 속력을 정합니다.
-- 예: Max Walk Speed 3.5 → 걷기 1.5, 달리기 6.0, 수영 2.2, 구르기 4.4 m/s
local Settings = {
    WalkScale = 1.5 / 3.5,
    SprintScale = 6.0 / 3.5,
    SwimScale = 2.2 / 3.5,
    RollScale = 4.4 / 3.5,
    TurnSpeed = 10.0,
    CameraDistance = 4.0,
    LookSensitivity = 0.003,
}

local Clip = {
    Hit_Chest = 7,
    Hit_Head = 8,
    Interact = 12,
    Pistol_Reload = 22,
    Pistol_Shoot = 23,
    Punch_Cross = 24,
    Punch_Jab = 25,
    Roll = 27,
    Spell_Simple_Shoot = 35,
    Sword_Attack = 39,
}

local UnitY = Vector.new(0, 1, 0)
local UnitZ = Vector.new(0, 0, 1)
local Back = Vector.new(-1, 0, 0)

local function Clamp(Value, Minimum, Maximum)
    return math.max(Minimum, math.min(Value, Maximum))
end

local function WrapAngle(Angle)
    return (Angle + math.pi) % (2 * math.pi) - math.pi
end

local function Axis(Positive, Negative)
    return (Input.IsDown(Positive) and 1 or 0) - (Input.IsDown(Negative) and 1 or 0)
end

local function UpdateAnimation()
    State.mMesh:SetAnimGraphFloat("Speed", State.mSpeed)
    State.mMesh:SetAnimGraphFloat("VerticalSpeed", State.mVerticalSpeed)
    State.mMesh:SetAnimGraphFloat("AimPitch", Clamp(State.mPitch / 0.58, -1, 1))
    State.mMesh:SetAnimGraphFloat("AimWeight", Clamp(1 - State.mSpeed / 5, 0.45, 1))
    State.mMesh:SetAnimGraphBool("IsInAir", not State.mGrounded)
    State.mMesh:SetAnimGraphBool("IsCrouching", State.mCrouch)
    State.mMesh:SetAnimGraphBool("IsSwimming", State.mSwim)
    State.mMesh:SetAnimGraphBool("IsAiming", State.mAim)
    State.mMesh:SetAnimGraphBool("WantsAction", State.mAction)
    State.mMesh:SetAnimGraphBool("WantsHit", State.mHit)
    State.mMesh:SetAnimGraphBool("IsDancing", State.mDance)
    State.mMesh:SetAnimGraphBool("IsDead", State.mDead)
end

local function ResetPlayer()
    Actor:SetActorTransform(State.mSpawn)
    State.mMovement:StopMovementImmediately()
    State.mVerticalSpeed = 0
    State.mFacing = 0
    State.mYaw = 0
    State.mPitch = -0.22
    State.mCameraArm = 0
    State.mSpeed = 0
    State.mBusyAge = 0
    State.mGrounded = true
    State.mCrouch = false
    State.mSwim = false
    State.mAim = false
    State.mDance = false
    State.mDead = false
    State.mAction = false
    State.mHit = false
    State.mBusy = ""
    State.mActionName = ""

    UpdateAnimation()
end

local function StartAction(Name)
    State.mActionName = Name
    State.mMesh:SetAnimGraphFloat("ActionClip", Clip[Name])
    State.mMesh:RestartAnimGraphPlayer("Action Player")
    State.mAction = true
    State.mHit = false
    State.mDance = false
    State.mBusy = "Action"
    State.mBusyAge = 0
end

local function StartHit()
    State.mMesh:SetAnimGraphFloat("HitClip", Clip[State.mAlternateHit and "Hit_Head" or "Hit_Chest"])
    State.mMesh:RestartAnimGraphPlayer("Hit Player")
    State.mAlternateHit = not State.mAlternateHit
    State.mHit = true
    State.mAction = false
    State.mDance = false
    State.mBusy = "Hit"
    State.mBusyAge = 0
end

-- 언리얼 Top Down 템플릿의 클릭 이동: 커서가 보일 때 왼쪽 클릭한 지형·메시 지점으로 길을 찾아 걷습니다.
-- 걷기는 엔진(UPathFollowingComponent → CharacterMovement)이 하고, 여기서는 목적지만 넘깁니다.
local function ClickToMove()
    local PathFollowing = State.mPathFollowing
    if not PathFollowing or State.mDead or not Input.ShouldShowMouseCursor() or not Input.WasPressed(Key.MouseLeft) then
        return
    end

    local Hit = World.GetHitResultUnderCursor()
    if Hit then
        PathFollowing:SimpleMoveToLocation(Hit.Location)
    end
end

local function UpdateControls()
    if Input.WasPressed(Key.Delete) then
        State.mDead = true
        State.mDance = false
        State.mBusy = ""
        State.mAction = false
        State.mHit = false
    end

    if State.mDead then
        return
    end

    if Input.WasPressed(Key.C) and State.mGrounded then
        State.mCrouch = not State.mCrouch
        State.mSwim = false
    end

    if Input.WasPressed(Key.V) and State.mGrounded then
        State.mSwim = not State.mSwim
        State.mCrouch = false
    end

    State.mAim = not State.mSwim and not State.mCrouch and Input.IsDown(Key.MouseRight)

    if Input.WasPressed(Key.H) and State.mGrounded then
        StartHit()
    elseif State.mBusy == "" and State.mGrounded and not State.mSwim then
        if Input.WasPressed(Key.F) then
            State.mDance = not State.mDance
        elseif Input.WasPressed(Key.Q) then
            StartAction("Roll")
        elseif Input.WasPressed(Key.R) then
            StartAction("Pistol_Reload")
        elseif Input.WasPressed(Key.E) then
            StartAction("Interact")
        elseif Input.WasPressed(Key.X) then
            StartAction("Sword_Attack")
        elseif Input.WasPressed(Key.K) then
            StartAction("Spell_Simple_Shoot")
        elseif Input.WasPressed(Key.MouseLeft) and not Input.ShouldShowMouseCursor() then
            -- 커서가 보이면 왼쪽 클릭은 클릭 이동(ClickToMove)에 쓰므로 펀치하지 않습니다.
            StartAction(State.mAim and "Pistol_Shoot" or (State.mAlternatePunch and "Punch_Cross" or "Punch_Jab"))
            State.mAlternatePunch = not State.mAlternatePunch
        end
    end

    if Input.WasPressed(Key.Space) and State.mGrounded and State.mBusy == "" and not State.mSwim and not State.mDance then
        Actor:Jump()
    end
end

-- 이동은 캐릭터의 UCharacterMovementComponent가 맡습니다(가속·제동, 경사, 벽 미끄러짐, 턱 넘기, 낙하).
-- 여기서는 이번 프레임의 최고 속력과 입력 방향만 넘기고, 애니메이션에 쓸 속도와 공중 여부를 읽어 옵니다.
local function MovePlayer(Step)
    local Forward = Vector.new(math.cos(State.mYaw), math.sin(State.mYaw), 0)
    local Right = Vector.new(-Forward.y, Forward.x, 0)
    local Direction = Forward * Axis(Key.W, Key.S) + Right * Axis(Key.D, Key.A)
    if Direction:LengthSquared() > 1 then
        Direction = Direction:Normalized()
    end

    -- 클릭 이동은 엔진(UPathFollowingComponent → CharacterMovement)이 걷게 합니다. 여기서는 키를 누르면 취소만 합니다(시작은 ClickToMove).
    local PathFollowing = State.mPathFollowing
    if PathFollowing and Direction:LengthSquared() > 0.0001 and PathFollowing:IsFollowingPath() then
        PathFollowing:AbortPathMove()
    end

    local Sprint = Input.IsDown(Key.Shift) or Input.IsDown(Key.LeftShift) or Input.IsDown(Key.RightShift)
    local Scale = State.mSwim and Settings.SwimScale or ((State.mCrouch or State.mAim or Input.IsDown(Key.Z)) and Settings.WalkScale or (Sprint and Settings.SprintScale or 1))
    local Rolling = State.mBusy == "Action" and State.mActionName == "Roll"
    local Blocked = State.mDead or State.mDance or (State.mBusy ~= "" and not Rolling)

    if Rolling then
        State.mMovement:SetMaxWalkSpeed(State.mBaseSpeed * Settings.RollScale)
        Actor:AddMovementInput(Vector.new(math.cos(State.mFacing), math.sin(State.mFacing), 0))
    else
        State.mMovement:SetMaxWalkSpeed(State.mBaseSpeed * Scale)
        if not Blocked then
            Actor:AddMovementInput(Direction)
        end
    end

    -- 키 입력이 없으면 실제로 움직이는 방향(클릭 이동 등)을 바라봅니다(언리얼 bOrientRotationToMovement). 0.5 m/s 이하는 무시합니다.
    local Facing = Direction
    if Facing:LengthSquared() <= 0.0001 then
        local Moving = State.mMovement:GetVelocity()
        local Horizontal = Vector.new(Moving.x, Moving.y, 0)
        if Horizontal:LengthSquared() > 0.25 then
            Facing = Horizontal
        end
    end

    if State.mAim or (not Blocked and not Rolling and Facing:LengthSquared() > 0.0001) then
        local Target = State.mAim and State.mYaw or math.atan2(Facing.y, Facing.x)
        local Turn = WrapAngle(Target - State.mFacing)
        local MaxTurn = Settings.TurnSpeed * Step
        State.mFacing = WrapAngle(State.mFacing + Clamp(Turn, -MaxTurn, MaxTurn))
    end

    local Velocity = State.mMovement:GetVelocity()
    State.mSpeed = Vector.new(Velocity.x, Velocity.y, 0):Length()
    State.mVerticalSpeed = Velocity.z
    State.mGrounded = not State.mMovement:IsFalling()

    if Actor:GetActorLocation().z < -10 then
        ResetPlayer()
        return
    end

    -- 회전은 막힐 일이 없으므로 쓸지 않고 루트 캡슐만 돌립니다. 메시는 캡슐을 따라 함께 돕니다.
    local Player = Actor:GetActorTransform()
    Player.Rotation = Quat.new(UnitZ, State.mFacing) * State.mSpawn.Rotation
    Actor:SetActorTransform(Player)
end

local function UpdateCamera(Step)
    local Rotation = (Quat.new(UnitZ, State.mYaw) * Quat.new(UnitY, -State.mPitch)):Normalized()
    -- 루트가 캡슐이므로 액터 위치는 캡슐 중심(발에서 0.9 m 위)입니다.
    local Target = Actor:GetActorLocation() + UnitZ * (State.mCrouch and 0.22 or 0.5)
    local Direction = Rotation:RotateVector(Back)
    local Obstacle = World.Raycast(Target, Direction, Actor)
    local Distance = Settings.CameraDistance * (State.mAim and 0.75 or 1)
    local Limit = Obstacle.IsHit and Clamp(Obstacle.Distance - 0.20, 0.20, Distance) or Distance
    State.mCameraArm = State.mCameraArm <= 0 and Limit or math.min(Limit, State.mCameraArm + Step * 8)

    local Camera = State.mCamera:GetActorTransform()
    Camera.Location = Target + Direction * State.mCameraArm
    Camera.Rotation = Rotation
    State.mCamera:SetActorTransform(Camera)
end

function BeginPlay()
    State.mMesh = assert(Actor:GetComponentByClass("USkeletalMeshComponent"), "The third person character needs a skeletal mesh.")
    State.mCamera = assert(World.FindActor("Follow Camera"), "The follow camera is missing.")
    assert(World.SetActiveCamera(State.mCamera), "The follow camera needs a camera component.")
    State.mMovement = assert(Actor:GetComponentByClass("UCharacterMovementComponent"), "The third person character needs a CharacterMovement component.")
    State.mBaseSpeed = State.mMovement:GetMaxWalkSpeed()
    State.mSpawn = Actor:GetActorTransform()
    -- 없어도 됩니다. 붙어 있으면 클릭 이동을 씁니다.
    State.mPathFollowing = Actor:GetComponentByClass("UPathFollowingComponent")

    ResetPlayer()
    UpdateCamera(0)
end

function Tick(DeltaTime)
    local Step = Clamp(DeltaTime, 0, 0.05)
    local MouseX, MouseY = Input.GetMouseDelta()
    State.mYaw = WrapAngle(State.mYaw + MouseX * Settings.LookSensitivity)
    State.mPitch = Clamp(State.mPitch - MouseY * Settings.LookSensitivity, -1.15, 0.9)
    State.mBusyAge = State.mBusyAge + Step

    if Input.WasPressed(Key.Backspace) then
        ResetPlayer()
    end

    UpdateControls()
    ClickToMove()

    if State.mBusyAge > 0.12 and State.mBusy == "Action" and State.mMesh:IsAnimGraphPlayerFinished("Action Player") then
        State.mBusy = ""
        State.mAction = false
    end

    if State.mBusyAge > 0.12 and State.mBusy == "Hit" and State.mMesh:IsAnimGraphPlayerFinished("Hit Player") then
        State.mBusy = ""
        State.mHit = false
    end

    MovePlayer(Step)
    UpdateAnimation()
    UpdateCamera(Step)
end
