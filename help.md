# Controls
Move with WASD and look with mouse, obviously. But there's more! You can cycle the
block you're holding (check the top right!) with Q/E. You can also increase/decrease
the render distance with the -/+ keys.

# Other Controls:
Space - Fly up
Shift - Fly down

1 - Toggle Opaque
2 - Toggle Transparent
3 - Toggle Wireframe
4 - Toggle distance shading

# HUD
The top left section is the render info. The green number there is the FPS, you can
set a max FPS in the settings.ini file as well. The Blue numbers are the amount of
triangles rendered, vertices, transparent fragments (pixels).

The bottom left (yellow) section is the player information. This has the XYZ
coordinates, the render distance, and what block you're looking at.

The top right just displays what block you are going to place, and its name.

# Scripting
The scripting api is very simple right now, and it's very easy to use!
Press the backtick, grave, tilde whatever you wanna call it key to open the console.
This is a child window, and you can't close the main window until it is also closed.

Using the scr/ folder you can write custom scripts and run them from the console as well.
All the functions, constants, and variables available are detailed below. </> Will be used for
either/or arguments, and variations will exist for arguments that can use arrays.

## Functions
### `block` module
`block.set(x:int, y:int, z:int, <id:int/name:string>)`
`block.set(pos:{3:int}, <id:int/name:string>)`

`block.get(pos:{3:int}) : string`

`block.fill(x1:int, y1:int, z1:int, x2:int, y2:int, z2:int, <id:int/name:string>)`
`block.fill(from:{3:int}, to:{3:int}, <id:int/name:string>)`

### `script` module
`script.run(name:string)`


## Variables
If you modify these they will update the actual values in the game!
### `player`
`player.pos = {3:int}`
`player.rot = {3:number}`
### Example
`player.pos[1] = -12` (x)
`player.pos[2] = -12` (y)
`player.pos[3] = -12` (z)

## Constants
The player constants are updated every frame but changing them does not do anything.
Block constants are read only.
### `player`
`player.look = {3:int}` block you're looking at
`player.looking:bool` whether you are looking at a block
`player.lookface = {3:int}` direction vector for the face you're looking at
(use this one to place as the right click would)
### `block.Name`
You use the name exactly as it is displayed onscreen in the Held part of the UI.
That is, with a capital letter. To remove blocks you want `block.Air`!