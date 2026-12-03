-- Used by play_test.py: takes screenshots at fixed times and presses controls according to
-- HODL_PRESS: "none", "start" (coin and start only) or "all" (then the joystick too).
-- Times are in video frames.

-- A machine reset (a watchdog, say) loads this script again. Keep the first copy running.
if hodl_notifier then return end

local mode = os.getenv("HODL_PRESS") or "none"

-- { name of the control as MAME lists it, first frame held, last frame held, joystick? }
local presses = {
    { "Coin 1",         360, 372 },
    { "1 Player Start", 480, 492 },
    { "P1 Right",       660, 750, true },
    { "P1 Down",        751, 840, true },
}
local snapshots = { [300] = true, [600] = true, [900] = true }
local last_frame = 905

local function find(name)
    for _, port in pairs(manager.machine.ioport.ports) do
        for field_name, field in pairs(port.fields) do
            if field_name == name then return field end
        end
    end
end

local fields = {}
for _, step in ipairs(presses) do
    local field = find(step[1])
    if field then
        fields[step[1]] = field
    else
        print("HODL missing control: " .. step[1])
    end
end

local frame = 0
-- Kept in a global so the notifier is not thrown away.
hodl_notifier = emu.add_machine_frame_notifier(function()
    frame = frame + 1
    if mode ~= "none" then
        for _, step in ipairs(presses) do
            local field = fields[step[1]]
            if field and (mode == "all" or not step[4]) then
                if frame == step[2] then field:set_value(1) end
                if frame == step[3] then field:clear_value() end
            end
        end
    end
    if snapshots[frame] then
        manager.machine.video:snapshot()
        print("HODL snapshot at frame " .. frame)
    end
    if frame == last_frame then manager.machine:exit() end
end)
