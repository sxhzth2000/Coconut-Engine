-- orbit_bust.lua: circle this entity around the MarbleBust centerpiece.
-- Demonstrates find_entity(name) + entity transform API for a decorative orb.

local radius      = 1.35
local height      = 1.35   -- above MarbleBust entity origin
local angular_spd = 0.70   -- radians per second
local center_x, center_y, center_z = 0.0, 0.0, 0.0
local angle       = 0.0

function on_start(self)
    local target = find_entity("MarbleBust")
    if target ~= nil and target:is_valid() then
        center_x, center_y, center_z = target:get_position()
    else
        center_x, center_y, center_z = self:get_position()
    end
    local x, _, z = self:get_position()
    angle = math.atan(z - center_z, x - center_x)
    log("orbit_bust.lua: start on '" .. self:get_name() .. "'")
end

function on_update(self, dt)
    angle = angle + angular_spd * dt
    local x = center_x + math.cos(angle) * radius
    local z = center_z + math.sin(angle) * radius
    self:set_position(x, center_y + height, z)
end
