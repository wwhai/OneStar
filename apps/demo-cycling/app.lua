local app = {}

local function rect(x, y, width, height, color, radius)
    os.ui.rect({x = x, y = y, width = width, height = height,
        color = color, radius = radius or 0})
end

local function label(x, y, text, color)
    os.ui.label({x = x, y = y, text = text, color = color})
end

local function digit(x, y, segments)
    local positions = {
        a = {10, 0, 40, 10}, b = {50, 10, 10, 40},
        c = {50, 60, 10, 40}, d = {10, 100, 40, 10},
        e = {0, 60, 10, 40}, f = {0, 10, 10, 40},
        g = {10, 50, 40, 10}
    }
    for segment in segments:gmatch(".") do
        local p = positions[segment]
        rect(x + p[1], y + p[2], p[3], p[4], 0xf3fbff, 3)
    end
end

function app:onStart()
    local width, height = os.ui.display_size()
    if width < 640 or height < 480 then
        label(12, 12, "Requires 640x480 display", 0x203040)
        return
    end
    local x = math.floor((width - 640) / 2)
    local y = math.floor((height - 480) / 2)

    rect(x, y, 640, 480, 0x0b1621)
    label(x + 24, y + 22, "ONE / RIDE", 0x71e5d0)
    label(x + 494, y + 22, "DEMO DATA", 0x8da8b7)
    rect(x + 24, y + 64, 356, 250, 0x172b3d, 12)
    label(x + 44, y + 82, "SPEED", 0x91acbb)
    digit(x + 52, y + 125, "abged")
    digit(x + 126, y + 125, "fgbc")
    rect(x + 197, y + 225, 10, 10, 0xf3fbff, 3)
    digit(x + 218, y + 125, "afgecd")
    label(x + 286, y + 211, "km/h", 0x71e5d0)
    rect(x + 44, y + 277, 266, 6, 0x294253, 3)
    rect(x + 44, y + 277, 164, 6, 0x71e5d0, 3)

    rect(x + 396, y + 64, 220, 118, 0x172b3d, 12)
    label(x + 416, y + 82, "DISTANCE", 0x91acbb)
    label(x + 416, y + 127, "42.8 km", 0xf3fbff)
    rect(x + 396, y + 196, 220, 118, 0x172b3d, 12)
    label(x + 416, y + 214, "RIDE TIME", 0x91acbb)
    label(x + 416, y + 259, "01:37:24", 0xf3fbff)

    rect(x + 24, y + 330, 592, 126, 0x172b3d, 12)
    label(x + 44, y + 350, "AVG SPEED", 0x91acbb)
    label(x + 44, y + 393, "26.3 km/h", 0xf3fbff)
    rect(x + 218, y + 354, 2, 70, 0x294253)
    label(x + 240, y + 350, "MAX SPEED", 0x91acbb)
    label(x + 240, y + 393, "45.1 km/h", 0xf3fbff)
    rect(x + 414, y + 354, 2, 70, 0x294253)
    label(x + 436, y + 350, "ELEVATION", 0x91acbb)
    label(x + 436, y + 393, "386 m", 0xf3fbff)
end

return app
