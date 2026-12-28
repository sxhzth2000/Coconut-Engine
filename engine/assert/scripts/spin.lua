-- spin.lua: rotate this entity around the Y axis.
--
-- Lifecycle callbacks (all optional):
--   on_start(self)        called once after the script is loaded (or reloaded)
--   on_update(self, dt)   called every frame, dt in seconds
--   on_destroy(self)      called when the component/entity is removed
--
-- Entity API (see Inspector -> LuaScriptComponent for the full list):
--   self:get_name()
--   self:get_position() / self:set_position(x, y, z)
--   self:get_rotation() / self:set_rotation(x, y, z)          -- radians
--   self:get_rotation_degrees() / self:set_rotation_degrees(x, y, z)
--   self:get_scale() / self:set_scale(x, y, z)
--   self:get_world_position()
--   find_entity("Name")  -> entity or nil
--   log("...")

local speed = 1.6  -- radians per second

function on_start(self)
    log("spin.lua: start on '" .. self:get_name() .. "'")
end

function on_update(self, dt)
    local rx, ry, rz = self:get_rotation()
    self:set_rotation(rx, ry + speed * dt, rz)
end

function on_destroy(self)
    log("spin.lua: stop on '" .. self:get_name() .. "'")
end
