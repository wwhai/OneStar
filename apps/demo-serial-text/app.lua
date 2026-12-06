local app = {}
local demo = "Hello from OneStar.\nThis is a serial text example.\nEnd of demo."

function app:cancel()
    if self.timer then
        os.timer.cancel(self.timer)
        self.timer = nil
    end
end

function app:play()
    self:cancel()
    if not self.lines or #self.lines == 0 then return end
    self.line = 1
    os.ui.set_text(self.status, "Playing")
    self.timer = os.timer.start(1000, function()
        local text = self.lines[self.line]
        os.log.print(text)
        os.ui.set_text(self.output, text)
        self.line = self.line + 1
        if self.line > #self.lines then
            self:cancel()
            os.ui.set_text(self.status, "Done")
        end
    end, true)
end

function app:onStart()
    local display_width, display_height = os.ui.display_size()
    local ox = math.floor((display_width - 320) / 2)
    local oy = math.floor((display_height - 240) / 2)
    os.ui.rect({x = ox + 8, y = oy + 84, width = 304, height = 68,
        color = 0xf0f6ff, border_color = 0x5ca7ff, border_width = 1, radius = 4})
    os.ui.label({text = "Serial Text", x = ox + 95, y = oy + 10})
    self.source = os.ui.label({text = "", x = ox + 12, y = oy + 40, width = 296})
    self.output = os.ui.label({text = "", x = ox + 12, y = oy + 90, width = 296, height = 55})
    self.status = os.ui.label({text = "", x = ox + 12, y = oy + 157})
    os.ui.button({
        text = "Replay", x = ox + 95, y = oy + 190, width = 130, height = 38,
        onClick = function() self:play() end
    })
    local text, err = os.fs.read("text.txt")
    if text == nil then
        if err ~= "not found" then
            local message = "Text read failed: " .. err
            os.ui.set_text(self.status, message)
            os.log.print(message)
            return
        end
        text = demo
        os.ui.set_text(self.source, "Demo text. Add data/text.txt to use your own.")
    else
        os.ui.set_text(self.source, "Source: data/text.txt")
    end
    if #text == 0 then
        os.ui.set_text(self.status, "Text file is empty")
        return
    end
    self.lines = {}
    text = text:gsub("\r\n", "\n")
    if text:sub(-1) == "\n" then text = text:sub(1, -2) end
    for line in (text .. "\n"):gmatch("(.-)\n") do
        self.lines[#self.lines + 1] = line
    end
    self:play()
end

function app:onKey(key)
    if key == "ok" then self:play() end
end

function app:onStop()
    self:cancel()
end

return app
