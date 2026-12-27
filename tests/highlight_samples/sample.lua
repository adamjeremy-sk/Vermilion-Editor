-- a comment
--[[ a longer
comment ]]
local text = [[a long
string]]
function Box:new(name, ...)
    local n = 0x1F + 3.5e2
    if name ~= nil and not false then return "one\n" .. 'two' end
    for i = 1, #text do print(string.format("%d", i)) end
end
