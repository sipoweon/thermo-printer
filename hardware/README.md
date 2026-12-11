# ThermoCam Enclosure

A slim, 3D-printable handheld enclosure for [ThermoCam](../README.md): the Elecrow AI Camera Module (camera, display and ESP32 on one board), a LiPo LP803450 battery and a 12 mm (M12) push button used as the shutter trigger.

Overall size: approx. 92 × 63 × 27 mm (22 mm thick outside the button block).

## Files

| Folder | File | Content |
|---|---|---|
| `STEP/` | `ThermoCam_Enclosure_Assembly.step` | Front housing, back cover, all screws and placeholders for battery, button and nut |
| `STEP/` | `ThermoCam_Housing_Front.step` | Front housing (camera side) |
| `STEP/` | `ThermoCam_Housing_BackCover.step` | Back cover (display side) |
| `Print/` | `ThermoCam_Housing_Front.3mf` / `.stl` | Front housing, already oriented for printing |
| `Print/` | `ThermoCam_Housing_BackCover.3mf` / `.stl` | Back cover, already oriented for printing |

The camera module itself is not included. Use the STEP model provided by its manufacturer.

## Bill of materials

| Qty | Part | Notes |
|---|---|---|
| 1 | Elecrow AI Camera Module | Top PMMA plate (camera side) removed. Its M2 screws are reused (see below). |
| 1 | LiPo battery LP803450 | Max. 34.2 × 53 × 8.1 mm |
| 1 | JST SH 1.0 mm plug, 2-pin | Battery connector for the module, if your battery doesn't have one. Check polarity against the **+** mark on the board. |
| 1 | Push button M12, momentary | M12x1 thread, head Ø17.5 mm, panel thickness up to 5 mm, with hex nut 14 mm across flats |
| 6 | M3 × 8 pan head screw | Head Ø6 mm, self-tapping into the printed bosses. **The only screws you need to buy.** |

From the module you reuse:

| Qty | Part | Used for |
|---|---|---|
| 3 | M2 × 4.5 pan head screw | Front, into the board standoffs |
| 2 | M2 × 8 countersunk screw | Display side, through the PMMA plate into the board standoffs |

## Printing

| Part | Orientation | Supports |
|---|---|---|
| Front housing | Standing on the flat end face on the battery side | None. The button block has 45° flanks. |
| Back cover | Flat, outer face down | None |

The 3MF and STL files are already in print orientation.

**Recommended settings**
- PLA or PETG, 0.2 mm layer height
- At least 3 perimeters, so the M3 screws have enough material to cut into
- Brim for the front housing: it is tall (92 mm) on a small footprint

Inside the front housing, the end wall on the camera side is printed as a bridge of about 55 mm. It is not visible from the outside. Most slicers handle it without supports.

## Assembly

1. **Button:** Insert the M12 button from the outside into the side block. Fit the hex nut from the inside; the pocket keeps it from turning.
2. **Wiring:** Solder the button wires to the **GND** and **RX** pins of the 4-pin UART socket (photo below). Leave VCC and TX free. Nothing to configure, the firmware already enables the pull-up on RX. Details: [External shutter button](../README.md#external-shutter-button) in the main README.
3. **Board:** Place the camera board into the front housing and fix it with 3 × M2 × 4.5 screws from the front.
4. **Display:** Fix the display with 2 × M2 × 8 countersunk screws. Their heads stand out slightly; matching pockets are in the back cover.
5. **Battery:** Plug the battery into the JST SH socket marked **+** on the board. Place it crosswise next to the display. The ribs in the front housing hold it in place.
6. **Back cover:** Close the housing with 6 × M3 × 8 pan head screws. The heads sit flush in the counterbores.

![Button wires on the UART socket: black to GND, red to RX](uart-mod.png)

## Features

- 120° field of view through a conical lens opening
- microSD card can be removed through a slot at the top end
- USB-C opening for charging and flashing
- Reset and AI buttons are reachable with a toothpick through funnel-shaped guide channels
- Speaker grille and microphone opening

## License

Same as the rest of the repository: [MIT](../LICENSE).
