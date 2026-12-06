local app = {}

function app:onStart(ctx)
    os.log.print("START " .. ctx.id)
end

function app:onLoop(dt)
    if not self.host then
        self.host = require("host")
        os.log.print("MODULE " .. self.host.message())
    elseif not self.checked then
        assert(not pcall(self.host.message))
        assert(not pcall(require, "host"))
        self.checked = true
        os.log.print("MODULE_UNREGISTERED")
    end
end

function app:onKey(key)
    os.log.print("KEY " .. key)
end

function app:onTouch(x, y, event)
    os.log.print("TOUCH " .. event .. " " .. x .. " " .. y)
end

function app:onStop()
    os.log.print("STOP")
end

return app
