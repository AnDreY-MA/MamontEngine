---@class Player : Script
local Player = {
    currentTransform = nil
}

local newPosition = Vector3.new(4.0, 10.0, -3.0)

function Player:OnBegin()
    Log.Info("OnBegin")

    local tag = self.Owner:GetTagComponent()

    Log.Info(tag.name)

    self.currentTransform = self.Owner:GetTransformComponent()
end

function Player:OnUpdate(deltaTime)

end

function Player:OnEnd()
    Log.Info("OnEnd")
end

return Player