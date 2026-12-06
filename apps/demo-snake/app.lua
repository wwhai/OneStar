local app = {}
local width, height = 16, 10

function app:place_food()
    local occupied = {}
    for _, cell in ipairs(self.snake) do occupied[(cell.y - 1) * width + cell.x] = true end
    local free = width * height - #self.snake
    if free == 0 then
        self.won = true
        self.food = nil
        return
    end
    local choice = math.random(free)
    for y = 1, height do
        for x = 1, width do
            if not occupied[(y - 1) * width + x] then
                choice = choice - 1
                if choice == 0 then
                    self.food = {x = x, y = y}
                    return
                end
            end
        end
    end
end

function app:render()
    local text = "Score: " .. self.score
    if self.over then text = "Game over - OK to restart"
    elseif self.won then text = "You win - OK to restart" end
    os.ui.set_text(self.status, text)
    local head = self.snake[1]
    os.ui.set_pos(self.head_view, self.ox + 33 + (head.x - 1) * 16,
        self.oy + 29 + (head.y - 1) * 16)
    if self.food then
        os.ui.set_pos(self.food_view, self.ox + 33 + (self.food.x - 1) * 16,
            self.oy + 29 + (self.food.y - 1) * 16)
    else os.ui.set_pos(self.food_view, -1000, 0) end
    local occupied = self.occupied
    for i = 1, width * height do occupied[i] = false end
    for i = 2, #self.snake do
        local cell = self.snake[i]
        occupied[(cell.y - 1) * width + cell.x] = true
    end
    local count = 0
    for y = 1, height do
        local x = 1
        while x <= width do
            if occupied[(y - 1) * width + x] then
                local start = x
                repeat x = x + 1 until x > width or not occupied[(y - 1) * width + x]
                count = count + 1
                self.run_x[count], self.run_y[count], self.run_length[count] = start, y, x - start
            else
                x = x + 1
            end
        end
    end
    for _, body in ipairs(self.body_views) do body.used = false end
    for i = 1, count do
        self.run_views[i] = nil
        for _, body in ipairs(self.body_views) do
            if not body.used and body.length == self.run_length[i] then
                body.used = true
                self.run_views[i] = body
                break
            end
        end
    end
    local removed = false
    for i = #self.body_views, 1, -1 do
        if not self.body_views[i].used then
            os.ui.destroy(self.body_views[i].view)
            table.remove(self.body_views, i)
            removed = true
        end
    end
    for i = 1, count do
        local body = self.run_views[i]
        if not body then
            body = {length = self.run_length[i], view = os.ui.rect({
                x = -1000, y = 0, width = self.run_length[i] * 16 - 2, height = 14,
                color = 0x238f65, radius = 3
            })}
            self.body_views[#self.body_views + 1] = body
            self.run_views[i] = body
        end
        os.ui.set_pos(body.view, self.ox + 33 + (self.run_x[i] - 1) * 16,
            self.oy + 29 + (self.run_y[i] - 1) * 16)
    end
    for i = count + 1, #self.run_views do self.run_views[i] = nil end
    -- Destroyed UI userdata needs finalization before the Lua heap fills.
    if removed then collectgarbage("step", 64) end
end

function app:reset()
    self.snake = {{x = 8, y = 5}, {x = 7, y = 5}, {x = 6, y = 5}}
    self.dx, self.dy, self.elapsed, self.score = 1, 0, 0, 0
    self.over, self.won, self.turned = false, false, false
    self:place_food()
    self:render()
end

function app:step()
    local head = {x = self.snake[1].x + self.dx, y = self.snake[1].y + self.dy}
    local grows = head.x == self.food.x and head.y == self.food.y
    self.turned = false
    if head.x < 1 or head.x > width or head.y < 1 or head.y > height then
        self.over = true
    else
        -- The tail vacates its cell on a non-growing move.
        for i = 1, #self.snake - (grows and 0 or 1) do
            if self.snake[i].x == head.x and self.snake[i].y == head.y then self.over = true end
        end
    end
    if not self.over then
        table.insert(self.snake, 1, head)
        if grows then
            self.score = self.score + 1
            self:place_food()
        else
            table.remove(self.snake)
        end
    end
    self:render()
end

function app:onStart()
    local display_width, display_height = os.ui.display_size()
    self.ox = math.floor((display_width - 320) / 2)
    self.oy = math.floor((display_height - 240) / 2)
    self.body_views, self.occupied = {}, {}
    self.run_x, self.run_y, self.run_length, self.run_views = {}, {}, {}, {}
    self.status = os.ui.label({text = "", x = self.ox + 12, y = self.oy + 2})
    os.ui.rect({x = self.ox + 30, y = self.oy + 26, width = 260, height = 164,
        color = 0x152836, border_color = 0x365568, border_width = 2, radius = 3})
    self.food_view = os.ui.rect({x = -1000, y = 0, width = 14, height = 14,
        color = 0xffbd3d, radius = 7})
    self.head_view = os.ui.rect({x = -1000, y = 0, width = 14, height = 14,
        color = 0x48d987, radius = 3})
    local keys = {"left", "up", "down", "right", "ok"}
    local names = {"Left", "Up", "Down", "Right", "Reset"}
    for i, key in ipairs(keys) do
        os.ui.button({
            text = names[i], x = self.ox + 8 + (i - 1) * 62, y = self.oy + 195,
            width = 56, height = 36,
            onClick = function() self:onKey(key) end
        })
    end
    self:reset()
end

function app:onKey(key)
    if key == "ok" then self:reset(); return end
    if self.over or self.won or self.turned then return end
    local directions = {left = {-1, 0}, right = {1, 0}, up = {0, -1}, down = {0, 1}}
    local direction = directions[key]
    if direction and not (direction[1] == -self.dx and direction[2] == -self.dy) then
        self.dx, self.dy = direction[1], direction[2]
        self.turned = true
    end
end

function app:onLoop(dt)
    if self.over or self.won then return end
    self.elapsed = self.elapsed + math.min(dt, 250)
    while self.elapsed >= 150 and not self.over and not self.won do
        self.elapsed = self.elapsed - 150
        self:step()
    end
end

return app
