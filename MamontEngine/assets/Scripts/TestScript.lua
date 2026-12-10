---@class Player : Script

local Player = {
	currentTransform = Vector3.new(0.0, 0.0, 0.0);
}

local newPosition = Vector3.new(4.0, 10.0, -3.0)

function Player:BeginPlay()
	
	local name = Player.Owner:GetTagComponent()
	Log.Info(name.name)

	Player.currentTransform = Player.Owner:GetTransformComponent()
end

function Player:Update(dt)
	Player.currentTransform:SetPosition(newPosition)

	if Input.IsKeyPressed(Key.A) then
		Log.Info("A pressed")
	end
end

return Player