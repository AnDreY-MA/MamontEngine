---@class Player : Script

local Player = {
    currentTransform = nil
}

local newPosition = Vector3.new(4.0, 10.0, -3.0)

function Player:OnBegin()
    local tag = self.Owner:GetTagComponent()
    Log.Info(tag.name)
    self.currentTransform = self.Owner:GetTransformComponent()
    
    if self.currentTransform == nil then
        Log.Info("transform component is not valid")
    end
end

function Player:OnUpdate(deltaTime)
    self.currentTransform:SetPosition(newPosition)
end

function Player:OnEnd()
    Log.Info("OnEnd")
end

return Player