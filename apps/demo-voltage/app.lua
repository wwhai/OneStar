local app = {}

function app:onStart()
    local display_width, display_height = os.ui.display_size()
    local ox = math.floor((display_width - 320) / 2)
    local oy = math.floor((display_height - 240) / 2)
    os.ui.label({text = "ADC Voltage", x = ox + 95, y = oy + 25})
    self.output = os.ui.label({text = "Waiting for first sample...", x = ox + 20, y = oy + 65, width = 280})
    os.ui.line({x1 = ox + 30, y1 = oy + 130, x2 = ox + 290, y2 = oy + 130,
        width = 4, color = 0x5ca7ff})
    os.ui.label({text = "0", x = ox + 25, y = oy + 138})
    os.ui.label({text = "3.3V+", x = ox + 253, y = oy + 138})
    local marker = os.ui.point({x = -995, y = 5, size = 10, color = 0xffb020})
    os.ui.label({
        text = "Sample interval: 5 seconds\nInput is selected by the host.\nSIM means synthetic PC data.",
        x = ox + 20, y = oy + 164, width = 280
    })
    self.timer = os.timer.start(5000, function()
        local mv, simulated = os.adc.read()
        local text
        if mv == nil then
            text = "ADC error: " .. simulated
            os.ui.set_pos(marker, -1000, 0)
        else
            text = string.format("%s %d.%03d V", simulated and "[SIM]" or "[ADC]",
                math.floor(mv / 1000), mv % 1000)
            os.ui.set_pos(marker, ox + 25 + math.floor(math.min(mv, 3300) * 260 / 3300), oy + 125)
        end
        os.ui.set_text(self.output, text)
        os.log.print(text)
    end, true)
end

function app:onStop()
    if self.timer then
        os.timer.cancel(self.timer)
        self.timer = nil
    end
end

return app
