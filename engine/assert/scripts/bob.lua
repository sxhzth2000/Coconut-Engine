-- bob.lua: bob this entity up and down around its starting height.
-- Try it by changing Script path in Inspector to "assert/scripts/bob.lua".

local amplitude  = 0.35   -- metres
local frequency  = 1.2    -- cycles per second
local base_x, base_y, base_z = 0.0, 0.0, 0.0
local elapsed    = 0.0

function on_start(self)
    base_x, base_y, base_z = self:get_position()
    elapsed = 0.0
    log("bob.lua: start on '" .. self:get_name() .. "'")
end

function on_update(self, dt)
    elapsed = elapsed + dt
    local offset = math.sin(elapsed * frequency * 2.0 * math.pi) * amplitude
    self:set_position(base_x, base_y + offset, base_z)
end
