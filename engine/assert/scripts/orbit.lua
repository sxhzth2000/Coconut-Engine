-- orbit.lua: circle this entity around the entity named "Monster" (if present).
-- Demonstrates find_entity(name) and the entity methods on another object.

local radius      = 1.6
local angular_spd = 0.8   -- radians per second
local center_x, center_y, center_z = 0.0, 0.0, 0.0
local angle       = 0.0

function on_start(self)
    local target = find_entity("Monster")
    if target ~= nil and target:is_valid() then
        center_x, center_y, center_z = target:get_position()
    else
        center_x, center_y, center_z = self:get_position()
    end
    local x, _, z = self:get_position()
    angle = math.atan(z - center_z, x - center_x)
    log("orbit.lua: start on '" .. self:get_name() .. "'")
end

function on_update(self, dt)
    angle = angle + angular_spd * dt
    local x = center_x + math.cos(angle) * radius
    local z = center_z + math.sin(angle) * radius
    self:set_position(x, center_y + 1.2, z)
end
