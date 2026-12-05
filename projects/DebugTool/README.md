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
