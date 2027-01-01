# Game pads and joysticks

LeptOS reads game pads and joysticks plugged into USB: Xbox controllers,
PlayStation controllers, and any pad or joystick that is a USB HID device.
Programs get them through one service, `inputd`, in the same shape
whatever the pad: SDL 2 games (as joysticks and game controllers), Lua
games (`gfx.pads`), Doom and LeptOS GP. **Settings > Game Controllers**
shows a pad live and sets its dead zones, calibration and button layout,
for each user.

## Which pads

| Pad | How it is read | Tried |
|---|---|---|
| Xbox One and Series (Microsoft's and other makers' pads that speak GIP) | `xbox.c`: Microsoft's Gaming Input Protocol on a vendor interface (class ff/47/d0): powered on, light lit, acknowledged; the Xbox button; Share on Series pads; rumble | yes: an Xbox Series pad (045e:0b12) in VirtualBox. Share's place is unconfirmed |
| Xbox 360, wired (and other XInput pads) | `xbox.c`: the XInput reports (class ff/5d/01); the ring of lights set to "player 1"; rumble | no |
| DualShock 4, DualSense (and Edge) | HID, with a built-in mapping (`lib/padmap.c`); rumble through an output report (the DualShock's light bar blue) | no |
| Logitech F310, F510, F710 in D mode | HID, with a built-in mapping | no |
| Any other HID pad or joystick | HID: its report descriptor read (`lib/hidparse.c`), every button, axis and hat; as it comes, or made standard with a mapping (below) | a recorded descriptor, in `make hid-check` |

Not read: wireless receivers that are not HID (the Xbox Wireless Adapter,
the Xbox 360 Wireless Receiver), Bluetooth (LeptOS has none), the Switch
Pro Controller (it needs a handshake of its own first), and the
PlayStation pads' touchpad, motion sensors and battery level. At most 4
pads at a time from the USB driver, 8 in the pad service.

The Xbox and PlayStation pads, and the mapped ones, are in the **standard
layout**: the same buttons and axes in the same order, whoever made them
(below). Any other pad is **raw**: buttons 1, 2, 3..., axes in its
descriptor's order, and its hat.

## The standard layout

| Buttons (bit, `rat/pad.h`) | | Axes | |
|---|---|---|---|
| 0 `PAD_A` | A, Cross | 0 | left stick X |
| 1 `PAD_B` | B, Circle | 1 | left stick Y (down is +) |
| 2 `PAD_X` | X, Square | 2 | right stick X |
| 3 `PAD_Y` | Y, Triangle | 3 | right stick Y (down is +) |
| 4 `PAD_LB` | left shoulder | 4 | left trigger |
| 5 `PAD_RB` | right shoulder | 5 | right trigger |
| 6 `PAD_BACK` | Back, View, Share (PS4), Create (PS5) | | |
| 7 `PAD_START` | Start, Menu, Options | | |
| 8 `PAD_LSTICK` | left stick pressed | | |
| 9 `PAD_RSTICK` | right stick pressed | | |
| 10 `PAD_GUIDE` | the Xbox button, the PS button | | |
| 11 `PAD_MISC` | Share (Xbox Series), the touchpad pressed (PS) | | |

Axes run from -32768 to 32767. A stick rests near 0; a trigger runs from
-32768 (let go) to 32767 (pressed fully). The D-pad is the hat: up 1,
right 2, down 4, left 8, diagonals as two bits together.

## Using pads in a program

**SDL 2** (`docs/sdl2.md`): pads are joysticks, and the standard ones are
game controllers at once (`SDL_IsGameController`), with
`SDL_CONTROLLERDEVICEADDED` and `REMOVED` as they come and go, and
`SDL_GameControllerRumble`. A raw pad becomes a controller with
`SDL_GameControllerAddMapping`, as on other systems. The SDL demo shows a
controller and moves a ball with it.

**Lua** (gfx 1.8, `lua_api.md`): `gfx.pads()` lists them, `gfx.pad(id)`
reads one (`st.a`, `st.lx`, `st.rt`...), `gfx.rumble(id, strong, weak,
ms)` shakes it. A game reads its pad once a frame:

```lua
local p = gfx.pads()[1]
if p and p.standard then
  local st = gfx.pad(p.id)
  if st then
    steer = st.lx              -- -1 .. 1
    gas = st.rt                -- 0 .. 1
    if st.a then jump() end
  end
end
```

**C, directly** (`rat/pad.h`): every request is a call to `inputd`, which
registers as `input`:

| Request | What |
|---|---|
| `PAD_LIST` | the pads: id, type, flags (standard, rumble, hat), buttons, axes, USB ids, name, a serial that changes with each plug-in |
| `PAD_STATE` | one pad's state now (`struct pad_raw`), with the user's settings applied |
| `PAD_RAWSTATE` | the same, as its driver fed it (the settings panel reads this) |
| `PAD_WATCH`, `PAD_UNWATCH` | a `PAD_EVENT` message on each change, and when a pad comes or goes. A full mailbox drops events: read `PAD_STATE` when a state must not be missed |
| `PAD_RUMBLE` | the big and the small motor (0..65535) for up to 10 seconds; 0 stops |
| `PAD_CONFIG`, `PAD_CONFIG_CLEAR` | the user's settings for a model of pad (below) |

Only root and the user at the screen may read the pads, or set them:
a pad, like the keyboard, belongs to whoever sits there. `PAD_ATTACH`,
`PAD_FEED` and `PAD_DETACH` are for drivers (root).

**Doom** plays with the first pad: the left stick moves and strafes, the
right stick turns, A or RT fires, X opens doors, LT or the left stick
pressed runs, B held strafes, LB and RB change weapons, Start is the
menu, Back or Y the map. **LeptOS GP** steers with the left stick, and
takes the right trigger as the throttle and the left as the brake, each
by how far it is pressed (`leptgp.md`).

## Settings: Game Controllers

**Settings > Game Controllers** (`padset`) shows the pad plugged in: a
drawing of a standard pad with every button lit while it is held and
both sticks where they are, or a raw pad's numbered buttons, axes and
hat. Page Up and Page Down choose another pad when there are several.
Below are the settings of that **model** (every pad with the same USB
ids):

- **Dead zone**, for each stick, 0 to 50%: how far it must move before it
  counts. The rest of the way is stretched, so the edge still reads full.
  A stick that drifts at rest wants about 10%.
- **Calibrate**: let go of everything and press Enter, then move both
  sticks all the way round and press both triggers fully, and press Enter.
  Each axis that moved is stretched from where it rested to its two ends.
  For a pad that rests off centre, or never reaches the edge.
- **Remap buttons**: press each button the panel names in turn (Esc skips
  one, Backspace goes back a step). On a standard pad this swaps buttons;
  on a raw pad it makes it standard, so every game can use it.
- **Test rumble**: the big motor, then the small one.
- **Reset this controller**: its own ways again.

A change applies at once, in every program, and is saved at once; there
is no OK button. The settings are kept in `~/.config/gamepads` (or
`$LOCALAPPDATA/gamepads`), one block per model:

```
pad=045e:0b12
deadzone=10,8
cal=0,-32100,250,32300
map=a:b1,b:b0,x:b2,y:b3,...
```

`deadzone` is the left and right stick's, `cal` an axis with its low end,
its rest and its high end, `map` a mapping. The desktop hands the file to
`inputd` at login, and the last user's settings go then.

## Mappings

A mapping is written as SDL's game controller database writes one: a
list of `target:source`. The targets are SDL's (`a b x y leftshoulder
rightshoulder back start leftstick rightstick guide misc1 dpup dpright
dpdown dpleft leftx lefty rightx righty lefttrigger righttrigger`); the
sources are the pad's raw buttons and axes, counted from 0 as LeptOS reads
them: `b3` a button, `a2` an axis, `+a1` and `-a1` half of one, `a2~` an
axis turned round, `h0.4` the hat's down. Lines copied from SDL's
`gamecontrollerdb.txt` may need their numbers changed, since another
system can count a pad's buttons differently; Remap buttons makes a
correct one.

## The command

`pads` lists the pads; `pads watch [N]` prints each change (until Ctrl-C,
or N changes); `pads state ID` prints a pad's state now; `pads rumble ID
[MS]` makes it rumble (a second, both motors at half). See `commands.md`.

## How it is made

```
USB pad -> xhcid (pad.c: HID, xbox.c: Xbox) -- PAD_ATTACH / PAD_FEED --> inputd (pads.c)
                                                                   |   settings applied
           programs: SDL, gfx.pads, Doom, padset  <-- PAD_STATE ----+
           rumble: program -- PAD_RUMBLE --> inputd -- message --> xhcid --> the pad
```

- `xhcid` finds a pad by its interface: HID (class 3) with a report
  descriptor that `hidparse` finds buttons or axes in, or an Xbox
  interface. `padfeed.c` attaches it to `inputd` as soon as it is found,
  and feeds its state on every change.
- A pad that fails right after it is plugged in (VirtualBox sometimes
  hands one over half-ready) is reset on its port and set up again, twice
  at most.
- Rumble goes back from `inputd` to the driver as a message, never a
  call: the driver calls `inputd` to feed it, and two services calling
  each other could wait for each other forever. `inputd` stops the
  motors when the time asked for is up, even if the program has ended.
- The SDL driver (`src/user/lib/sdl2/SDL_leptosjoystick.c`) asks for the
  state at each update rather than watching, because the program's
  mailbox also carries its window events.

## Testing

In the boot tests, `padtest` checks the pad service with a pad of its own (attach,
feed, watch, state, rumble and its stop, the settings, another user
refused), `sdltest` the SDL controller, and `gfxpadtest.lua` the Lua
functions; with a real pad plugged in, the last two read it and rumble
it. On the build machine, `make hid-check` runs the HID parser and the
mappings over recorded descriptors, and `make xbox-check` the Xbox
decoding over recorded packets.

To try a real pad in VirtualBox, give the VM a USB filter for the pad's
maker (045e Microsoft, 054c Sony, 046d Logitech, ...) on its xHCI
controller, and plug the pad in after the VM has started; its name
appears in the kernel log (`logview`) and in `pads`.

## Limits

- The pads in the table above marked "no" have not met real hardware.
  Their protocols follow Linux's drivers and SDL's; reports from real pads
  are welcome (the driver logs the first packet of each unknown kind).
- No force feedback beyond the two motors (no trigger motors, no
  effects), no lights other than the Xbox 360 ring and the DualShock bar,
  no battery levels, no audio jacks on pads.
- A pad's raw numbering is LeptOS's own (the HID usage order), not
  Windows' or Linux's.
- Settings are per model, not per pad: two identical pads share them.
