# Skins

A skin changes the desktop's whole look: shapes and edges, sizes, colors,
fonts and wallpaper. A color scheme changes only the colors. Choose one in
Control Panel > Display > Appearance > **Skin**; it applies at once to window
frames, the taskbar, the Start menu and every Wayland 95 program.

| Folder | Skin |
|---|---|
| `windows95` | Windows 95, the default: the 3D edges, and any of the color schemes |
| `home-panel` | Home Panel: dark, thin lines, rounded corners, cyan for what's active |
| `solaris-11` | Solaris 11's desktop, GNOME 2 with the Nimbus theme: pale blue-gray, shaded buttons, colored window buttons |
| `nextstep` | NeXTSTEP 3's desktop: black and two grays, square 3D edges, black title bars with a button at each end, a bar along the bottom to resize by |

A skin is data only: a folder named after its id (`a`-`z`, `0`-`9` and `-`)
with a `skin.ini` and the files it names. Nothing in it is ever run.
Installed skins are in `share/wayland95/skins`; in a build tree they are in
`build/skins`, next to the programs. (`WAYLAND95_SKINS_DIR` names another
folder instead, for tests.) Installing skins from files isn't there yet.

## skin.ini

`key=value` lines in groups; a line that starts with `;` is a comment.

- **[Skin]** `Format=1`, `Name` (shown in the list) and `Style`: `bevel` (Win95's
  3D edges), `flat` (thin lines, rounded corners) or `square` (3D edges with
  NeXTSTEP's shapes, below).
- **[Colors]** `#rrggbb` or `#aarrggbb`. Leave the group out to use the color
  scheme's. With it, these are needed: `face`, `window`, `windowText`, `menu`,
  `menuText`, `selection`, `selectionText`, `activeTitle`, `activeTitle2`,
  `activeTitleText`, `inactiveTitle`, `inactiveTitle2`, `inactiveTitleText`.
  The others are in `home-panel/skin.ini`.
- **[Metrics]** whole numbers from 0 to 200, in pixels: `frame...` (the border,
  title bar, top corners and the strip to resize by), `caption...` (the title
  bar's buttons), `taskbar...`, and the radii of buttons, fields, menus, panels
  and selected items.
- **[Frame]** `Title=center`: window titles in the middle, not at the left.
- **[Fonts]** `Family`, `Heading` (above the Start menu), `Clock`, and `File1` to
  `File8`: font files in the folder. `Sharp=true` puts the letters' strokes on
  whole pixels, for fonts with hinting (as DejaVu Sans); without it text is
  drawn smoothly between them.
- **[Desktop]** `Wallpaper` (a file in the folder) and `WallpaperMode` (`center`,
  `tile`, `stretch`).
- **[StartMenu]** `Sidebar=false` for none, `Heading`, and `Label`, what the Start
  button says ("Start" without it). `Button=curved` (flat skins): instead of
  words, a shaded button as high as the taskbar, from its left end to a curved
  right side, with the `start` icon, which the skin then has to have.
- **[Icons]** `Programs=tint`: other companies' programs' icons in the skin's
  color. Leave it out to show them as they are.

A flat skin can be **shaded**, as `solaris-11` is, with more colors. Each part is
used only if all of its colors are there:

- Controls: `buttonTop`, `buttonFace`, `buttonBottom` from top to bottom, the same
  with `accentTop`, `accentFill`, `accentBottom` (the default button, what's
  chosen), `taskbarTop`, `taskbar`, `taskbarBottom` and `taskTop`, `taskFace`,
  `taskBottom` (the active window's task button). `buttonTop` turns it on.
- Window frames: `frameEdge` and `frameInner` make the frame solid, `frameBorder`
  wide (at least 4), with the title bar shaded downwards from `activeTitle` to
  `activeTitle2`.
- Window buttons: `captionClose`, `captionMaximize` and `captionMinimize`, each its
  own color in the active window; `captionMenu` adds a window menu button at the left.
- `menuSelection` (a menu's chosen entry), `progress`, `tip`, `counterFace` (Mines).

A **square** skin, as `nextstep` is, needs `highlight`, `light`, `edgeShadow` and
`dark` too: its 3D edges, from the lightest to the darkest (`shadow` is for lines
and less important text, so it has to be dark enough to read). It has:

- Window frames: a line `frameBorder` wide in `dark`, minimize and maximize at the
  title bar's left end and close at its right, and a bar `frameBottom` high (at
  least 6) along the bottom, with a groove where each corner to resize by begins.
- Controls: a scroll bar's two arrows side by side, menus of raised rows, tabs as
  a row of buttons, what's chosen or held down in white, a return arrow on the
  default button. Their small drawings are pixel by pixel (`Pixels95`).
- The Start menu's `Heading` as a title bar.

A skin that is missing, or has anything wrong in the first three groups, isn't
used at all: the desktop is Windows 95's and the log says why. The compositor
([skin.c](../compositor/skin.c)) and the programs
([skin.cpp](../apps/common/skin.cpp)) check the same things, so they always
agree; change both together.

## Icons

`icons/NAME.svg` is the skin's drawing for an icon, `icons/small/NAME.svg` a
simpler one for 20 pixels and less, if the big one isn't clear there.
`icons/16/NAME.svg`, `icons/20/` and `icons/24/`, on grids of those sizes, are
used at exactly 16, 20 and 24 pixels, as in toolbars, menus and lists: at 16 a 24
grid drawing's lines are two thirds of a pixel wide and lie between pixels, which
looks blurry. `python3 tests/fiticons.py skins/solaris-11` makes these from the
others, except those drawn by hand; run it after changing an icon. An icon
the skin has none for is Windows 95's own drawing, so a skin can have all, some
or none; nothing in `skin.ini` names them. `python3 tests/skinicons.py --list`
prints the names the desktop uses and says which a skin lacks.

An icon component asks for its own name first, then a shared one: Email's
Reply is `mail-reply`, else `reply`; a file's is `file-pdf`, else `pdf`; the
Studio's toolbox has `el-button`. Badges (`badge-ok`, `badge-error`,
`badge-problem`, `shortcut`, `vpn-badge`) are drawn over a corner of another.

Home Panel's are on a 24 grid, lines 1.6 wide with round ends (1.8 in
`small/`), soft cyan `#a8f4fc` with 16% of it as fill; amber `#ffc48a` for
documents, warnings and Shut Down, `#ff8a5c` for errors and deleting, `#8ff0b8`
for "OK" and "go". They're all drawn for this project. Use only `path`, `g`,
`rect` and `mask`: no text, links or scripts. A disabled icon is the same one,
dimmed.

Solaris 11's are the same shapes filled and shaded, with a dark outline
(`#34495f`), and for the ones seen most, drawings of their own; none is GNOME's
or Oracle's. `linearGradient` is allowed too.

NeXTSTEP's are Solaris 11's shapes in black and grays with a few quiet colors, and
drawings of its own for the desktop's; none is NeXT's, nor is its logo there.

In QML, draw one with `SkinIcon { source: Theme.icon(["name"], size) }`; it's
`""` where the skin has none, and the component draws Windows 95's then.

**Marks.** `mark-check`, `mark-close`, `mark-up` and so on are the check marks,
arrows and crosses on controls; `suit-...` and `card-...` are Solitaire's suits
and the upper half of its court cards (40x34; the card turns it for the lower).
They're drawn in `currentColor`, which becomes the control's own color. In QML a
mark is a `Mark95` where a `Text` would be (`Theme.markNames` says which
character is which mark), or `Theme.mark("mark-check", color)`. The window
frames' own symbols are the compositor's (`draw_flat_button()`).

**Games.** `mine-...` are the Mines pieces. Colors: `table`, `tableLine`,
`cardFace`, `cardEdge`, `cardBlack`, `cardRed` (with these last and `cardFace`
the cards are the skin's), `cardChosen`, `mineTile`, `mine1` to `mine8`,
`mineHit`, `counterOn`, `counterOff`. Without them a game is as in Windows 95.

**Other companies' programs** keep icons of their own, which aren't redrawn or
shipped. With `Programs=tint` in **[Icons]** the desktop shows them in shades of
`accentText`, worked out as they're shown
([skinimages.cpp](../apps/common/skinimages.cpp)), on a rounded tile from 24
pixels up. In the notification area small red, orange, yellow or green parts keep
their color, and an icon that asks for attention is shown as it is. Pictures in
notifications are never changed.

Not a skin's: what a chart or document shows.

**The login screen** can't read a person's skin: it has a Home Panel look of its
own ([sddm/wayland95](../sddm/wayland95)), chosen apart from the desktop's.

## What is kept

The choice is `Appearance/Skin` in `~/.config/wayland95/settings.ini`. The color
scheme and wallpaper you had stay there untouched, so choosing Windows 95 again
brings them back. A wallpaper or desktop color chosen while a skin with a
desktop of its own is on is kept for that skin alone (`[Skin-home-panel]`).
High Contrast is a color scheme: while it's on, the look is Windows 95's.

## In QML

Colors, radii and fonts are in `Theme`, edges in `Bevel` (`role` says what
it's the edge of, `active` draws it in the accent color). Text that Windows
95 draws in black uses `Theme.ink`, never no color or `"#000000"`: a dark
skin has light ink. A color that means something (red for an error, green for
a gain) is written `Theme.onWindow("#c00000")`, a pale background for text
`Theme.tint("#ffffe1")`: with Windows 95 they are that color, with a skin that
has ink of its own the same hue, light or dark enough to read.

What a document, a web page, an HTML message or a chart shows has
colors of its own and keeps them (documents and messages on white).

`tests/readable.py` (part of `tests/run.sh skins`) checks that a skin's text
colors stand out from its backgrounds and that no `Text` is left without one.

## Fonts

Inter, JetBrains Mono and Space Grotesk are under the SIL Open Font License
(`home-panel/fonts/OFL-*.txt`), as is Wayland 95 Sans, which is Liberation Sans
under a name of its own (`nextstep/fonts/OFL-Liberation.txt`; `Sharp=true` is for
a family, so a skin with it can't have Windows 95's own font). DejaVu Sans is under Bitstream Vera's
(`solaris-11/fonts/LICENSE-DejaVu.txt`).
