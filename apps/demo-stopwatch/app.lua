local app = {}

function app:render()
    os.ui.set_text(self.clock, string.format("%02d:%02d.%03d",
        math.floor(self.seconds / 60), self.seconds % 60, self.millis))
    os.ui.set_text(self.toggle, self.running and "Pause" or "Start")
    local angle = ((self.seconds % 60) + self.millis / 1000) * math.pi / 30 - math.pi / 2
    os.ui.set_pos(self.marker, self.ox + math.floor(90 + 54 * math.cos(angle)) - 4,
        self.oy + math.floor(100 + 54 * math.sin(angle)) - 4)
end

function app:reset()
    self.seconds, self.millis, self.running = 0, 0, false
    self:render()
end

function app:onStart()
    local display_width, display_height = os.ui.display_size()
    self.ox = math.floor((display_width - 320) / 2)
    self.oy = math.floor((display_height - 240) / 2)
    os.ui.label({text = "Stopwatch", x = self.ox + 100, y = self.oy + 6})
    os.ui.rect({x = self.ox + 20, y = self.oy + 30, width = 140, height = 140,
        color = 0x1b2b40, border_color = 0x456080, border_width = 2, radius = 70})
    for i = 0, 11 do
        local angle = i * math.pi / 6
        os.ui.point({x = self.ox + math.floor(90 + 62 * math.cos(angle)),
            y = self.oy + math.floor(100 + 62 * math.sin(angle)), size = 3, color = 0xa2b9cf})
    end
    self.marker = os.ui.point({x = -996, y = 4, size = 8, color = 0x33d6cf})
    self.clock = os.ui.label({text = "", x = self.ox + 49, y = self.oy + 92, color = 0xffffff})
    self.toggle = os.ui.button({
        text = "Start", x = self.ox + 180, y = self.oy + 52, width = 115, height = 42,
        onClick = function() self:onKey("ok") end
    })
    os.ui.button({
        text = "Reset", x = self.ox + 180, y = self.oy + 112, width = 115, height = 42,
        onClick = function() self:reset() end
    })
    os.ui.label({text = "OK: start/pause   Down: reset", x = self.ox + 22, y = self.oy + 185})
    self:reset()
end

function app:onKey(key)
    if key == "ok" then
        self.running = not self.running
        self:render()
    elseif key == "down" then
        self:reset()
    end
end

function app:onLoop(dt)
    if not self.running then return end
    local total = self.millis + dt
    self.seconds = self.seconds + math.floor(total / 1000)
    self.millis = total % 1000
    self:render()
end

return app
