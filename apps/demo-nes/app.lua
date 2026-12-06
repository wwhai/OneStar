local app = {}

local buttons = {
    up = "up",
    down = "down",
    left = "left",
    right = "right",
    a = "a",
    b = "b",
    ok = "start",
    select = "select"
}

local function status(text, x, y)
    os.ui.label({text = text, x = x, y = y, color = 0xffffff})
end

function app:onStart()
    local width, height = os.ui.display_size()
    if width < 256 or height < 240 then
        status("NES requires a 256x240 display.", 12, 12)
        return
    end
    local x = math.floor((width - 256) / 2)
    local y = math.floor((height - 240) / 2)
    self.screen = os.ui.image_data({
        width = 256,
        height = 240,
        x = x,
        y = y
    })
    self.frame_sequence = 0
    self.display_height = height
    self.pending_start = true
end

function app:onLoop()
    if self.pending_start then
        self.pending_start = false
        local loaded, nes = pcall(require, "nes")
        if not loaded then
            status("NES runtime is unavailable; use OneSim.", 12, 12)
            return
        end
        self.nes = nes
        local rom, err = os.fs.read("super-mario.nes")
        if not rom then
            status("Add super-mario.nes to this app's data folder.", 4, 4)
            os.log.print("NES ROM read failed: " .. tostring(err))
            return
        end
        local started, start_error = nes.start(rom)
        if not started then
            status("Could not start NES ROM.", 4, 4)
            os.log.print("NES start failed: " .. tostring(start_error))
            return
        end
        self.started = true
        if self.display_height > 256 then
            status("Arrows/WASD move  Z=A  X=B  Space/Enter=Start  RShift=Select",
                8, math.floor((self.display_height - 240) / 2) + 244)
        end
    end

    if not self.started then return end
    local sequence = self.nes.frame(self.screen, self.frame_sequence)
    if sequence ~= nil then
        self.frame_sequence = sequence
    elseif not self.nes.status() then
        local stopped, err = self.nes.stop()
        if not stopped then os.log.print("NES stop failed: " .. tostring(err)) end
        status("NES stopped; check the ROM and simulator log.", 4, 4)
        self.started = false
    end
end

function app:onKey(key, pressed)
    local button = buttons[key]
    if self.started and button ~= nil then
        self.nes.button(button, pressed)
    end
end

function app:onStop()
    if self.nes ~= nil and self.started then
        local stopped, err = self.nes.stop()
        if not stopped then os.log.print("NES stop failed: " .. tostring(err)) end
    end
end

return app
