reg set x1 5
reg set x2 7
reg set x3 99
reg set x4 99
reg get pc
step 1
reg get x3
reg get pc
step 2
reg get x4
reg set x1 0xffffffff
reg set x2 1
reg set x5 99
step 1
reg get x5
reg get pc
quit
