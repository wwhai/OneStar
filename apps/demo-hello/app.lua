local app = {}

function app:onStart(ctx)
    local display_width, display_height = os.ui.display_size()
    local ox = math.floor((display_width - 320) / 2)
    local oy = math.floor((display_height - 240) / 2)
    self.count = tonumber((os.fs.read("count.txt"))) or 0
    os.ui.rect({x = ox + 20, y = oy + 18, width = 280, height = 150,
        color = 0xe7f4ff, border_color = 0x5ca7ff, border_width = 1, radius = 8})
    self.title = os.ui.label({text = "Hello, OneStar!", x = ox + 35, y = oy + 30})
    self.counter = os.ui.label({text = "Count: " .. self.count, x = ox + 35, y = oy + 65})
    self.button = os.ui.button({
        text = "Tap me",
        x = ox + 35, y = oy + 105, width = 130, height = 45,
        onClick = function()
            self.count = self.count + 1
            os.ui.set_text(self.counter, "Count: " .. self.count)
            local ok, err = os.fs.write("count.txt", tostring(self.count))
            if not ok then os.log.print("Save failed: " .. err) end
        end
    })
    os.log.print("Started " .. ctx.id)
end

function app:onStop()
    os.log.print("Stopped demo-hello")
end

return app
