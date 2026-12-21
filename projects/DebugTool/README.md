# DebugTool.exe

Debug-only (Windows) companion tool. Opens a window with the same client size as `NarutoSenki.exe`
(`projects/NarutoSenki/lua/window.lua`) and hosts the **HUD editor**.

## HUD editor

Visual editor for every element of `HudLayer.cpp`: status ring, avatar, gears, minimap, score, kill feed,
skill / item buttons, joystick, and the duel-only enemy status and bench buttons. It draws them with the
game's own atlases (`Resources/*.plist`) and fonts, so what you see is what the game draws.

* **Layout button (top left)**: choose Desktop or Mobile, Normal or Duels, the preview screen shape
  (4:3 ... 21:9), snapping, grid and anchor display.
* **Drag** an element to move it. Arrows nudge (Shift x10, Ctrl x0.5), Shift locks the axis, Alt disables
  snapping, Ctrl+click picks the element underneath. The side panel has the element list, a 3x3 anchor
  picker and X / Y / Scale boxes (Up / Down arrows step them).
* In Duels mode an element follows its Normal placement until you move it (orange dot = own placement).
* **Ctrl+S** writes the layout into the `HUDLAYOUT:BEGIN` ... `HUDLAYOUT:END` block of `HudLayer.cpp`
  (previous file kept as `HudLayer.cpp.bak`). Only that block is touched. Rebuild the game to see the result.

Positions are `screen anchor point + (x, y)` in design units (Y up, 320 high), so a layout keeps working on
every screen shape. The element list lives in `HudModel.cpp` (catalog with the built-in defaults, which are
the layout that used to be hard coded). To add an element: add it to the catalog, then use
`HudLayout::place()` / `HudLayout::position()` for it in `HudLayer.cpp` and save once from the editor.

Command line: `DebugTool.exe [path to HudLayer.cpp or the repository folder]`. Without it the exe looks for
`HudLayer.cpp` upwards from its own folder, and otherwise asks.

Files: `Editor.cpp` (GDI+ / Win32 UI), `HudModel.*` (layout data, read / write of the block, no Windows code),
`Assets.*` (plist atlases and bitmap fonts, read the way this engine reads them), `main.cpp`.

## HP / CKR bar update modes

**Layout menu > HP / CKR bar update** has one entry for each of Player HP, Player CKR, Enemy HP and Enemy CKR:

* **Rotate** (default): the game's own update, unchanged.
* **Scale**: the bar is scaled by its current percentage along **X** or **Y**; the **anchor** (X: Left / Center / Right,
  Y: Top / Center / Bottom) is the edge that stays put. At 1% the bar keeps 1% of its size on that axis.

Ctrl+S writes the update code itself into the `HUDBARS:BEGIN` ... `HUDBARS:END` block of `HudLayer.cpp` (only the chosen
branch of each bar is emitted, there is no runtime option and nothing is added to the `HudLayer` class). Rebuild the game to
see it. Files: `BarModes.*` (model and code generator, no Windows code).

## Bar preview

The strip under the canvas has number boxes for **HP %**, **CKR %**, **Enemy HP %**, **Enemy CKR %**, **Max HP** and
**Chakra bars** (Enter applies, Up / Down step by 1, Shift x10, Tab moves on; the enemy boxes work in Duels only).
The four bars in the canvas are drawn at those percentages in their current update mode (Rotate or Scale), and the HP number,
EXP percent and chakra BARS labels follow the values. These values are for previewing only and are never saved.

## Z order

The side panel has a **Z order** box for the selected element (any element in the list). Type a number, or use Up / Down
(Shift x10). The canvas draws in that order and the numbers are saved in the `kZ` table of the `HUDLAYOUT` block;
`HudLayer.cpp` reads them through `HudLayout::z()` (and `HudLayout::place()`), so the game stacks the elements the same way.
The defaults are the values that used to be hard coded. "Reset to default" also resets the Z order.

Elements that live in the UI batch (status bar backgrounds, joystick, attack / skill / item buttons) are ordered against each
other only; as a group they sit at z 0, below the rest. The panel says so for those elements.

## Sprite images (replace per game mode)

Select a sprite and use **Image file...** in the side panel (under the position boxes) to show your own image
(png / jpg / bmp / gif) instead of the game's atlas frame, or **Atlas frame...** to show a frame of any plist the game
loads (same picker as Add from atlas...); **Game image** goes back. The setting belongs to the
game mode the editor is showing (Layout menu: Normal / Duels): replacing a sprite in Duels never changes it in the
normal modes, and the other way round. A green dot in the element list marks a replaced sprite in the current mode.

Ctrl+S writes the choice into the `HUDSKINS:BEGIN` ... `HUDSKINS:END` block of `HudLayer.cpp`: a generated function
`skinImage()` with one `case` per replaced sprite (Normal and Duel separately; an atlas frame is written as `"@frame_name.png"`), and nothing else is added to the
`HudLayer` class. An image picked from outside the game's `Resources` folder is copied to `Resources/HudSkins/` on
save (an image already inside `Resources` is used where it is). Without a replacement the game keeps its own image.

The replaced image is shown at its own size (position and scale of the element apply as before). A sprite in the UI
batch (status bar, attack / item buttons) is added to the layer instead when it has a replacement, because a batch
only takes one texture. Only sprites the game creates once can be replaced: the status bar, HP / chakra rings, minimap
frame, kill / death icons, attack and item buttons and the enemy status bar parts. Avatars, skill and bench icons and
gear slots are swapped while playing, so they are not offered. Files: `SpriteSkins.*` (model and code generator, no
Windows code).

## Custom sprites (Add sprite...)

**Add image...** in the top bar adds a plain image (never a button) to the HUD: pick a png / jpg / bmp / gif and it
appears in the middle of the screen under "Custom sprites" in the element list. **Add from atlas...** does the same
with a frame of a plist the game loads (UI.plist first, then the others): a filter box, the frame list and a preview.
In the side panel **Image file...** and **Atlas frame...** switch the selected sprite between the two sources. Drag it or use the side panel:
X / Y / Scale / Z and the anchor like any element, plus **Rotation** (degrees), **Opacity %**, **Flip X / Flip Y**,
**Normal / Duels** (the game modes it is shown in) and **Delete** (also the Delete key).
Position is stored per platform (Desktop / Mobile); the mode only decides whether the sprite is shown.

Ctrl+S writes them into the `HUDSPRITES:BEGIN` ... `HUDSPRITES:END` block of `HudLayer.cpp`: a generated
`addCustomSprites()` function with one `addCustomSprite(...)` statement per sprite (inside `if (duel)` /
`if (mobile)` where they differ; an atlas frame is created with its frame name and skipped if the game has not loaded that plist), called once at the end of `initHeroInterface()`. Images from outside `Resources`
are copied to `Resources/HudSkins/` on save. "Reset all" leaves custom sprites alone. Files: `CustomSprites.cpp`
(model members and code generator, no Windows code).

## Main menu

DebugTool.exe now starts with a main menu: **HUD editor** opens the editor described above; **Select screen editor**
opens the editor described below, **Game over screen editor** the result screen editor and **Story screen editor**
the one described at the end of this file. In the HUD editor the Layout menu has **Back to main menu** (it asks
about unsaved changes first). Starting `DebugTool.exe` with a path to `HudLayer.cpp` on the command line skips the menu
and opens the HUD editor directly, as before. Files: `MainMenu.*`.

## Select screen editor

Preview of the character select screen (`SelectLayer.lua`) at design height 320 (aspect button: 4:3 ... 21:9), with the
hero buttons of the page chosen in the top bar. Everything is kept separately for the game modes **Normal**, **Duels**
(Duels / Arcade) and **1 vs 1** (buttons at the top).

**Select and move:** click a part in the preview (yellow outline), drag it; arrow keys move it by 1 (Shift: 10).
Dragging the hero buttons changes the grid offsets. **Previous / Next** step through every part (also the ones that
cover the whole screen or are hidden behind others).

**Tab "Parts / sprites"** (per mode): Offset X / Y and **Z order** (the number is the real z order; the original one is
shown), **Image file...** / **Atlas frame...** (a frame of any plist the game loads, with filter and preview) to replace
the image, **Original** to undo all edits of that part in the mode. Parts: background, gold bars, clouds, menu bars,
title, page buttons, ranking / start / skill / skin-switch buttons, team slots (moves as one layer) and the team
background. The hero picture / name and the 1P marker are recreated by the game while playing, so they are not offered.

**Add image... / Add from atlas...** (top bar) add a plain sprite: anchor (the corner or edge x / y are measured from),
X, Y, scale, Z order, flip X / Y and the game modes it is shown in (Normal / Duels / 1 vs 1); Delete sprite (or the Delete key).
Its position is shared by the modes, the mode buttons only decide where it is shown.

**Tab "Grid"** (per mode):

- **Columns (n)** and **Rows per page (x)**: `Column = idx % n`, `Row = idx / n`, `Page = idx / (n * x)`
- **Padding X** (27 by default) and **Padding Y** (72): the distance between columns and rows
- **Group size** (4) and **Group padding** (10): a gap of that size opens before every group-size-th column
- **Offset X** (-36, from the middle of the screen) and **Offset Y** (-112, from the top)

Enter applies a box, Up / Down step it (Shift: x10), Tab moves on. Ctrl+S (or Save) writes `SelectLayer.lua`
(`SelectLayer.lua.bak` keeps the previous file; images from outside `Resources` are copied to `Resources/HudSkins/`).
Two generated blocks, both plain Lua, both reproduce the original screen exactly while nothing is edited:

- `SELECTGRID:BEGIN` ... `SELECTGRID:END` inside `SelectLayer:init()`: the eight grid values as local assignments in an
  `if self.isArenaMode ... elseif self.is1v1Mode ... else ... end`; the hero loop uses them.
- `SELECTEDIT:BEGIN` ... `SELECTEDIT:END` between the methods: `SelectLayer:skin(id, default)` (images),
  `SelectLayer:adjust(id, node, z)` (move and z order) and `SelectLayer:addCustomSprites()`. `init()` calls them where it
  creates the parts (`display.newSprite(self:skin('gold_left', '#gold_left.png'), ...)`,
  `self:addChild(gold_left, self:adjust('gold_left', gold_left, 1))`, ...).

The select screen has four page buttons, so more than four pages of heroes are not shown (the panel warns about it).
Files: `SelectEditor.*` (window), `SelectEdits.*` and `SelectModel.*` (models and Lua generators, no Windows code),
`Pickers.*` (image file / atlas frame dialogs).

## Story screen editor

Preview of the story screen (`StoryLayer.lua`, opened from the StartMenu login button) at design height 320 (aspect
button: 4:3 ... 21:9). It works like the Select screen editor, with one difference: the story screen has a single layout, so
there are no game modes, pages or grid.

**Parts** (click one in the preview, or use **Previous / Next**; the background can only be reached with Previous / Next):
background, menu bar (bottom), menu bar (top), title, label text and return button. For each: **Offset X / Y** (drag it, or
arrow keys, Shift x10), **Z order** (the original one is shown), and for every part that has an image **Image file...** /
**Atlas frame...** (a frame of any plist the game loads, with filter and preview). **Original** undoes every edit of the part.
The label is text (`ui.newTTFLabel`): it can be moved and re-ordered, its words are changed in `StoryLayer.lua`.

**Add image... / Add from atlas...** (top bar) add a plain sprite: anchor (the corner or edge X / Y are measured from), X, Y,
scale, Z order, flip X / Y; **Delete sprite** (or the Delete key). An atlas frame only shows in the game when its plist has
been loaded by then (`StoryLayer.lua` loads `Menu.plist`; add a `tools.addSprites('Other.plist')` line to `init()` for others).

Ctrl+S (or Save) writes `StoryLayer.lua` (`StoryLayer.lua.bak` keeps the previous file; images from outside `Resources` are copied
to `Resources/HudSkins/`). Only the `STORYEDIT:BEGIN` ... `STORYEDIT:END` block is rewritten: three plain Lua methods,
`StoryLayer:skin(id, default)` (images), `StoryLayer:adjust(id, node, z)` (move and z order) and `StoryLayer:addCustomSprites()`.
`init()` calls them where it creates each part, so the screen is unchanged while nothing is edited, and no C++ rebuild is needed.
To make a new part editable: add it to `parts()` in `StoryEdits.cpp`, call `self:skin(...)` / `self:adjust(...)` where
`init()` creates it, and draw it in `buildScene()` of `StoryEditor.cpp`.
Files: `StoryEditor.*` (window), `StoryEdits.*` (model and Lua generator, no Windows code), `Pickers.*` (image dialogs).
