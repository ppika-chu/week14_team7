local State = {}
local Up = Vector.new(0, 0, 1)
local UnitZ = Up
local StepHeight = 0.35
local WalkableFloorZ = 0.7
-- Rider capsule clears the horse even during a step-up. The seat pose offsets the visual root.
local RiderOffset = 1.66
local ReachDuration = 0.30
local OverviewDistance = 32

local function Clamp(x, low, high)
    return math.max(low, math.min(high, x))
end

local function WrapAngle(x)
    return (x + math.pi) % (2 * math.pi) - math.pi
end

local function Dot(a, b)
    return a.x * b.x + a.y * b.y + a.z * b.z
end

local function Axis(positive, negative)
    return (Input.IsDown(positive) and 1 or 0) - (Input.IsDown(negative) and 1 or 0)
end

local function SlideMove(Delta, Hit)
    for _ = 1, 3 do
        if not Hit.BlockingHit then
            return
        end

        local Remaining = Delta * (1 - Hit.Time)
        local Normal = Hit.Normal

        -- 걸을 수 없는 면(벽)에서는 위로 타고 오르지 않도록 수평 성분만으로 미끄러집니다.
        if Normal.z < WalkableFloorZ then
            Normal = Vector.new(Normal.x, Normal.y, 0)
            if Normal:LengthSquared() < 0.000001 then
                return
            end
            Normal = Normal:Normalized()
        end

        Delta = Remaining - Normal * Dot(Remaining, Normal)
        if Delta:LengthSquared() < 0.00000001 then
            return
        end

        _, Hit = State.body:AddActorWorldOffset(Delta, true)
    end
end

-- 계단처럼 낮은 턱에 막히면 StepHeight만큼 올라가 이동한 뒤 내려와, 딛을 수 있는 바닥이면 받아들입니다.
local function TryStepUp(Delta)
    local Start = State.body:GetActorLocation()
    State.body:AddActorWorldOffset(UnitZ * StepHeight, true)
    local Raised = State.body:GetActorLocation().z - Start.z
    local _, Forward = State.body:AddActorWorldOffset(Delta, true)
    local _, Floor = State.body:AddActorWorldOffset(UnitZ * -(Raised + 0.05), true)

    local Advanced = State.body:GetActorLocation() - Start
    local Progress = Vector.new(Advanced.x, Advanced.y, 0):LengthSquared()
    if not Floor.BlockingHit or Floor.Normal.z < WalkableFloorZ or (Forward.BlockingHit and Progress < 0.000001) then
        State.body:SetActorLocation(Start)
        return false
    end

    return true
end

-- 캡슐(루트 컴포넌트)을 PhysX로 쓸어 수평으로 옮깁니다. 낮은 턱은 올라서고, 나머지는 막은 면을 따라 미끄러집니다.
local function MoveHorizontal(Delta)
    if Delta:LengthSquared() < 0.0000000001 then
        return
    end

    local _, Hit = State.body:AddActorWorldOffset(Delta, true)
    if not Hit.BlockingHit then
        return
    end

    if State.grounded and Hit.Normal.z < WalkableFloorZ and TryStepUp(Delta * (1 - Hit.Time)) then
        return
    end

    SlideMove(Delta, Hit)
end

-- 아래로 쓸어 바닥을 찾습니다. 서 있던 중이면 StepHeight까지 내려가 계단과 경사로를 따라 붙습니다.
local function MoveVertical(VerticalDistance)
    if VerticalDistance > 0 then
        local _, Ceiling = State.body:AddActorWorldOffset(UnitZ * VerticalDistance, true)
        if Ceiling.BlockingHit then
            State.verticalSpeed = 0
        end
        State.grounded = false
        return
    end

    local Start = State.body:GetActorLocation()
    local Probe = State.grounded and math.min(VerticalDistance, -StepHeight) or VerticalDistance
    local _, Floor = State.body:AddActorWorldOffset(UnitZ * Probe, true)

    if Floor.BlockingHit and Floor.Normal.z >= WalkableFloorZ then
        State.grounded = true
        State.verticalSpeed = 0
        return
    end

    -- 바닥을 붙잡으려고 더 내려간 만큼은 되돌리고 낙하를 시작합니다.
    if State.grounded and not Floor.BlockingHit then
        State.body:SetActorLocation(Start + UnitZ * VerticalDistance)
    end
    State.grounded = false
end


local function SeatRider()
    local rider = Actor:GetActorTransform()
    rider.Location = State.horse:GetActorLocation() + Up * RiderOffset
    rider.Rotation = Quat.new(Up, State.facing)
    Actor:SetActorTransform(rider)
end

local function Mount()
    local here = Actor:GetActorLocation()
    local delta = State.horse:GetActorLocation() - here
    if delta:LengthSquared() > 1.65 * 1.65 or math.abs(delta.z) > 0.75 then return end
    local sight = World.Raycast(State.horse:GetActorLocation(), delta:Normalized() * -1, State.horse)
    if sight.IsHit and sight.Distance < delta:Length() - 0.55 then return end

    local head = State.horseMesh:GetBoneWorldLocation("neck")
    local tail = State.horseMesh:GetBoneWorldLocation("tail")
    local forward = head - tail
    State.facing = math.atan2(forward.y, forward.x)
    State.horseBasis = Quat.new(Up, -State.facing) * State.horse:GetActorTransform().Rotation
    State.body = State.horse
    State.riding = true
    Input.SetShowMouseCursor(false)
    -- 말 위에서는 클릭 이동을 쓰지 않습니다(경로 따라가기는 탄 사람 캡슐 높이로 도착을 판정합니다).
    if State.pathFollowing then State.pathFollowing:AbortPathMove() end
    State.velocity = Vector.new(0, 0, 0)
    State.verticalSpeed = 0
    SeatRider()
end

local function Dismount()
    local start = Actor:GetActorLocation()
    local side = Vector.new(-math.sin(State.facing), math.cos(State.facing), 0)
    for _, sign in ipairs({1, -1}) do
        local _, wall = Actor:AddActorWorldOffset(side * (sign * 1.05), true)
        if not wall.BlockingHit then
            local _, floor = Actor:AddActorWorldOffset(Up * -2.4, true)
            local feet = Actor:GetActorLocation().z - 0.525
            local horseFeet = State.horse:GetActorLocation().z - 0.72
            if floor.BlockingHit and not floor.StartPenetrating and floor.Normal.z >= WalkableFloorZ
                and math.abs(feet - horseFeet) <= StepHeight + 0.12 then
                State.riding = false
                State.body = Actor
                State.grounded = true
                State.velocity = Vector.new(0, 0, 0)
                State.verticalSpeed = 0
                State.horseMesh:SetAnimGraphFloat("Speed", 0)
                return
            end
        end
        Actor:SetActorLocation(start)
    end
end

local function SetClickMode(enabled)
    State.orbitDistance = nil
    Input.SetShowMouseCursor(enabled)
    if not enabled and State.pathFollowing then State.pathFollowing:AbortPathMove() end
end

local function Reset()
    SetClickMode(false)
    Actor:SetActorTransform(State.spawn)
    State.horse:SetActorTransform(State.stable)
    State.horseMesh:SetAnimGraphFloat("Speed", 0)
    State.skin:SetAnimGraphFloat("Riding", 0)
    State.skin:SetAnimGraphFloat("Reach", 0)
    State.skin:SetAnimGraphFloat("Speed", 0)
    State.body = Actor
    State.riding = false
    State.grounded = true
    State.velocity = Vector.new(0, 0, 0)
    State.verticalSpeed = 0
    State.facing = 0
    State.yaw = 0
    State.pitch = -0.33
    State.armTime = ReachDuration
    State.cameraArm = 0
    State.followView = nil
end

local function ToggleOverview()
    if State.followView then
        State.yaw = State.followView.yaw
        State.pitch = State.followView.pitch
        State.followView = nil
    else
        State.followView = { yaw = State.yaw, pitch = State.pitch }
        State.yaw = 0
        State.pitch = math.rad(-72)
    end
end

local function Move(dt)
    local forward = Vector.new(math.cos(State.yaw), math.sin(State.yaw), 0)
    local right = Vector.new(-forward.y, forward.x, 0)
    local direction = forward * Axis(Key.W, Key.S) + right * Axis(Key.D, Key.A)
    if direction:LengthSquared() > 1 then direction = direction:Normalized() end
    -- 클릭 이동: 키를 누르면 취소하고, 누르지 않으면 경로 따라가기가 계산한 방향으로 걷습니다.
    -- 이 컨트롤러는 CharacterMovement 없이 직접 움직이므로 엔진이 걷게 하는 대신 속도를 읽어 씁니다.
    local path = State.pathFollowing
    if path and not State.riding and path:IsFollowingPath() then
        if direction:LengthSquared() > 0 then
            path:AbortPathMove()
        else
            local pathVelocity = path:GetPathMoveVelocity()
            direction = Vector.new(pathVelocity.x, pathVelocity.y, 0)
            if direction:LengthSquared() > 0 then direction = direction:Normalized() end
        end
    end
    local slow = Input.IsDown(Key.Shift) or Input.IsDown(Key.LeftShift) or Input.IsDown(Key.RightShift)
    local speed = State.riding and (slow and 3.0 or 9.0) or (slow and 1.7 or 3.8)
    local delta = direction * speed - State.velocity
    local acceleration = 24 * (State.grounded and 1 or 0.35) * dt
    if delta:LengthSquared() > acceleration * acceleration then delta = delta:Normalized() * acceleration end
    State.velocity = State.velocity + delta
    if direction:LengthSquared() > 0 then
        local turn = WrapAngle(math.atan2(direction.y, direction.x) - State.facing)
        State.facing = WrapAngle(State.facing + Clamp(turn, -10 * dt, 10 * dt))
    end

    local prev = State.body:GetActorLocation()
    MoveHorizontal(State.velocity * dt)
    State.verticalSpeed = State.verticalSpeed - 15 * dt
    MoveVertical(State.verticalSpeed * dt)
    local pose = State.body:GetActorTransform()
    pose.Rotation = Quat.new(Up, State.facing)
    if State.riding then pose.Rotation = pose.Rotation * State.horseBasis end
    State.body:SetActorTransform(pose)
    local moved = pose.Location - prev
    local actualSpeed = dt > 0 and math.sqrt(moved.x * moved.x + moved.y * moved.y) / dt or 0
    if State.riding then
        SeatRider()
        State.horseMesh:SetAnimGraphFloat("Speed", actualSpeed)
    end
    State.skin:SetAnimGraphFloat("Speed", State.riding and 0 or actualSpeed)
    if pose.Location.z < -10 then Reset() end
end

local function UpdateCamera(dt)
    local rotation = Quat.new(Up, State.yaw) * Quat.new(Vector.new(0, 1, 0), -State.pitch)
    local target = Actor:GetActorLocation() + Up * (State.riding and -0.40 or 0.25)
    local back = rotation:RotateVector(Vector.new(-1, 0, 0))
    local distance = OverviewDistance
    if not State.followView then
        local obstacle = World.Raycast(target, back, Actor)
        distance = State.riding and 3.9 or 3.1
        local limit = obstacle.IsHit and Clamp(obstacle.Distance - 0.20, 0.20, distance) or distance
        State.cameraArm = State.cameraArm == 0 and limit or math.min(limit, State.cameraArm + dt * 8)
        distance = State.cameraArm
    end
    local camera = State.camera:GetActorTransform()
    camera.Location = target + back * distance
    camera.Rotation = rotation
    State.camera:SetActorTransform(camera)
end

-- 언리얼 Top Down 템플릿의 클릭 이동: 커서가 보일 때 왼쪽 클릭한 지형·메시 지점으로 길을 찾습니다.
local function ClickToMove()
    local path = State.pathFollowing
    if not path or State.riding or not Input.ShouldShowMouseCursor() or not Input.WasPressed(Key.MouseLeft) then
        return
    end

    local hit = World.GetHitResultUnderCursor()
    if hit then
        path:SimpleMoveToLocation(hit.Location)
    else
        path:AbortPathMove()
    end
end

function BeginPlay()
    State.skin = assert(Actor:GetComponentByName("Animal Hitori"))
    State.horse = assert(World.FindActor("Farm horse"))
    State.horseMesh = assert(State.horse:GetComponentByName("Farm horse mesh"))
    State.camera = assert(World.FindActor("Follow Camera"))
    assert(World.SetActiveCamera(State.camera))
    State.spawn = Actor:GetActorTransform()
    State.stable = State.horse:GetActorTransform()
    -- 없어도 됩니다. 붙어 있으면 클릭 이동을 씁니다.
    State.pathFollowing = Actor:GetComponentByClass("UPathFollowingComponent")
    Reset()
    UpdateCamera(0)
    Audio.PlayMusic("Audio/PelicanValley/TheValleyComesAlive.mp3", 0.35, true)
end

function Tick(deltaTime)
    local dt = Clamp(deltaTime, 0, 0.05)
    if State.pathFollowing and not State.riding and Input.WasPressed(Key.V) then
        SetClickMode(not Input.ShouldShowMouseCursor())
    end
    local clickMode = Input.ShouldShowMouseCursor()
    local orbiting = clickMode and Input.IsDown(Key.MouseRight)
    local dx, dy = Input.GetMouseDelta()
    if clickMode and Input.WasPressed(Key.MouseRight) then
        State.orbitDistance = 0
    end
    local interactClick = false
    if State.orbitDistance then
        if orbiting then
            State.orbitDistance = State.orbitDistance + math.abs(dx) + math.abs(dy)
        else
            interactClick = clickMode and State.orbitDistance < 4
            State.orbitDistance = nil
        end
    end
    if Input.WasPressed(Key.M) then
        ToggleOverview()
    elseif not clickMode or (orbiting and State.orbitDistance and State.orbitDistance >= 4) then
        State.yaw = WrapAngle(State.yaw + dx * 0.003)
        local pitch = State.pitch - dy * 0.003
        if State.followView then
            State.pitch = Clamp(pitch, math.rad(-85), math.rad(-58))
        else
            State.pitch = Clamp(pitch, -1.15, 0.9)
        end
    end
    if Input.WasPressed(Key.Backspace) then Reset() end
    local interact = interactClick or Input.WasPressed(Key.X) or (not clickMode and Input.WasPressed(Key.MouseRight))
    if State.grounded and interact then
        if State.riding then Dismount() else Mount() end
    end
    -- 커서가 보이면 왼쪽 클릭은 클릭 이동에 쓰므로 손 뻗기는 C로만 합니다.
    local reachClick = Input.WasPressed(Key.MouseLeft) and not Input.ShouldShowMouseCursor()
    if State.armTime >= ReachDuration and (reachClick or Input.WasPressed(Key.C)) then
        State.armTime = 0
    end
    if not State.riding and State.grounded and Input.WasPressed(Key.Space) then
        State.grounded = false
        State.verticalSpeed = 6
    end
    if not orbiting then ClickToMove() end
    Move(dt)
    State.armTime = math.min(ReachDuration, State.armTime + dt)
    local reach = math.sin(math.pi * State.armTime / ReachDuration)
    State.skin:SetAnimGraphFloat("Reach", reach * reach)
    State.skin:SetAnimGraphFloat("Riding", State.riding and 1 or 0)
    UpdateCamera(dt)
end
