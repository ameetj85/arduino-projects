# 16 x 16 WS2812B LED panel

An Arduino Uno R3 drives a 256-LED WS2812B pixel panel. It shows an orientation
test at power-up, then cycles through five effects: rainbow, plasma, fire,
green digital rain and scrolling text. Each effect runs for 20 seconds; the
optional push button skips to the next one.

## Why an Uno

The panel runs on 5 V, and WS2812B LEDs only reliably see a data signal as
high when it is above about 0.7 × their supply voltage (3.5 V at 5 V). The Uno's
ATmega328P has 5 V logic, so its data output drives the panel directly, with no
level shifter. 3.3 V boards such as the ESP32 often work without one, but not
reliably. An **Arduino Nano** (also 5 V) works the same way with the same pin
numbers.

The Uno has 2 KB of RAM; the 256 LEDs use 768 bytes of it. The sketch uses
about 57 % of RAM and 27 % of flash.

## Parts

- **Arduino Uno R3** (or a 5 V Nano) and a USB cable.
- **WS2812B 16 x 16 panel**, 256 LEDs, 5 V. At its input end it usually has a
  3-pin connector (thin red 5V, green DIN, white GND) and a separate pair of
  thick power leads (red 5V, black or white GND).
- **5 V DC power supply, 4 A or more**, with a barrel plug, for example an
  enclosed 5 V 4 A brick. A larger supply (such as 10 A) allows higher
  brightness; see [Power](#power).
- **Female DC barrel jack to screw-terminal adapter** that matches the
  supply's plug (5.5 x 2.1 mm is most common).
- **Half-size solderless breadboard** (30 columns, a power rail pair along
  each long edge).
- **330 Ω resistor** (orange, orange, brown, gold).
- **1000 µF electrolytic capacitor**, rated 6.3 V or more (10 V or 16 V is
  fine).
- Optional **6 mm 4-leg tactile push button**.
- Male-to-male jumper wires (green, blue and black are used in the drawing),
  and male jumpers or a matching 3-pin JST SM pigtail for the panel's
  connector.

## Wiring

![Breadboard wiring diagram](wiring.svg)

### How the parts link

The circuit has three separate jobs, and it helps to wire them in this order:

1. **Ground.** Every part must share one ground (0 V reference). The Uno,
   the power supply, the panel and the button all connect to the
   breadboard's ground (−) rails. This is the most important connection:
   WS2812B data is a voltage measured *against ground*, so if the Uno's
   ground is not joined to the panel's, the panel sees random noise instead
   of data.
2. **Panel power.** The supply feeds the panel directly through the
   screw-terminal DC jack and the panel's thick leads. This current (up to
   several amps) never passes through the breadboard or the Uno: breadboard
   contacts are rated for about 1 A, and the Uno can supply only about
   0.5 A from USB. The 1000 µF capacitor sits across the same two terminals
   and absorbs the surge when the supply is switched on and the sudden
   current changes when the LEDs change brightness.
3. **Signals.** Two low-current wires leave the Uno: the **data** line (D6,
   through the 330 Ω resistor, to the panel's DIN) and the **button** line
   (D2, through the button, to ground). The resistor damps ringing on the
   data wire and protects the first LED's input.

The Uno itself is powered by its USB cable. Its 5 V and the supply's 5 V are
never joined; only their grounds are.

### Breadboard basics

Holes are named by column number (1–30) and row letter (a–j). In each
column, holes **a–e are connected together**, and holes **f–j are connected
together** separately; the center gap separates the two halves. Different
columns are not connected. Each long **rail** (marked − and +) is connected
along its whole length. Some breadboards split each rail in the middle: if
the printed line along yours has a break, bridge it with a short jumper.
This circuit uses only the **− rails**; the + rails stay empty.

A component leg and the wire that joins it must go in **different holes of
the same connected column**, never in the same hole.

### Step by step

Unplug the USB cable and the 5 V supply before you start.

**Ground**

1. Black jumper: Uno **GND** (the header pin next to pin 13) to the top −
   rail, column 1.
2. Black jumper: top − rail, column 29, to the bottom − rail, column 29. This
   joins both ground rails.

**Data line**

3. 330 Ω resistor: one leg in **c8**, the other in **c12**. Resistors have
   no polarity. Column 8 is now the Uno side of the resistor and column 12
   the panel side.
4. Green jumper: Uno **D6** to **a8**.
5. Panel 3-pin connector, **green DIN** wire to **a12**.
6. Panel 3-pin connector, **white GND** wire to the top − rail, column 14.
   This ground runs alongside the data wire and gives the data signal a
   clean return path.
7. Panel 3-pin connector, **thin red 5V** wire: leave it unconnected and
   tape over its end so it cannot touch anything. The panel is powered
   through its thick leads instead, and this wire must never reach the Uno.

**Push button (optional)**

8. Push the button across the center gap with its legs in **e21, e23, f21
   and f23**. Each pair of legs that faces across the gap is always
   connected; pressing the button joins column 21 to column 23.
9. Blue jumper: Uno **D2** to **j21**.
10. Black jumper: **j23** to the bottom − rail, column 23.

The sketch turns on D2's internal pull-up resistor, so D2 reads HIGH until
the button pulls it to ground. If the effects change every moment without
the button being pressed, it is rotated 90°: turn it a quarter turn.

**Panel power**

11. Loosen both screws on the DC jack adapter.
12. **+ terminal:** the panel's **thick red** lead and the capacitor's
    **long (+) leg**.
13. **− terminal:** the panel's **thick black or white** lead, the
    capacitor's **short (−) leg** (the side with the stripe), and one end
    of a black jumper.
14. Tighten both screws and tug each wire to check it is held.
15. Plug the other end of that black jumper into the top − rail, column 27.
    This joins the supply's ground to the Uno's ground.

The capacitor is polarized: reversed, it can overheat and burst. Its stripe
and short leg are − and go to the − terminal.

### Before powering up

- Check with a multimeter (continuity or resistance) that the DC jack's +
  and − terminals are **not** shorted.
- Check that the Uno's GND, the DC jack's − terminal and the panel's white
  GND wire all show continuity with each other.
- Check that nothing connects the supply's + terminal to the breadboard or
  the Uno.

Then connect USB, upload the sketch (see [Software](#software)), and plug in
the 5 V supply. Either can be connected first.

### Connection summary

| Wire or part | From | To |
|---|---|---|
| Black jumper | Uno GND (by pin 13) | Top − rail, column 1 |
| Black jumper | Top − rail, column 29 | Bottom − rail, column 29 |
| 330 Ω resistor | c8 | c12 |
| Green jumper | Uno D6 | a8 |
| Panel DIN (green, thin) | Panel 3-pin input | a12 |
| Panel GND (white, thin) | Panel 3-pin input | Top − rail, column 14 |
| Panel 5V (red, thin) | Panel 3-pin input | Not connected; tape over the end |
| Push button | Legs in e21, e23, f21, f23 | Straddles the center gap |
| Blue jumper | Uno D2 | j21 |
| Black jumper | j23 | Bottom − rail, column 23 |
| Panel 5V (thick red) | Panel input end | DC jack + terminal |
| Panel GND (thick) | Panel input end | DC jack − terminal |
| 1000 µF capacitor | + leg: DC jack + terminal | − leg (stripe): DC jack − terminal |
| Black jumper | DC jack − terminal | Top − rail, column 27 |
| 5 V supply | Wall outlet | DC jack (barrel plug) |
| USB cable | Computer or USB charger | Uno USB port |

### Notes on the panel

- The panel has an **input** and an **output** end. Arrows printed on the back
  show the data direction: connect to the end the arrows point *away from*.
  The output end has the same wires; leave them unconnected.
- If your panel has only the 3-pin connector, connect its thin red wire to
  the + terminal and its white wire to the − terminal, run a black jumper
  from the − terminal to the rail as in step 15, and keep `MAX_MILLIAMPS`
  at 2000 or less: thin wires drop voltage at high current.
- **Never power the panel from the Uno's 5V pin.**

Once the sketch is uploaded, the Uno can run without a computer: power its
USB port from a phone charger.

## Power

Each LED draws up to about 60 mA at full white, so all 256 can draw about
15 A. The sketch limits this in two ways:

- `BRIGHTNESS = 60` (out of 255) sets the overall level. This is already bright
  indoors.
- `MAX_MILLIAMPS = 3000` makes FastLED dim any frame that would draw more than
  3 A. Set it to about 80 % of your supply's rating, for example 8000 for a
  10 A supply.

Above about 4 A, also run the output end's thick leads to the DC jack's +
and − terminals (or use heavier wire), so the far LEDs do not turn dim or
orange.

## Software

1. In the Arduino IDE, open **Library Manager** and install **FastLED** by
   Daniel Garcia (tested with 3.10).
2. Open `led-strip.ino`, choose **Tools > Board > Arduino Uno** and the correct
   port, and upload. With arduino-cli:

   ```
   arduino-cli compile -b arduino:avr:uno --upload -p COM3 .
   ```

3. Plug in the 5 V supply. The panel shows the orientation test for four
   seconds, then starts the effects.

To change the scrolling text, edit `MESSAGE`. The font has capital letters,
digits and common punctuation; lower-case letters appear as capitals.

## Checking the panel layout

Panels are wired in different patterns, so the power-up test shows where the
sketch thinks the corners are. With the panel the right way up you should see:

- a dim **white line along the top row**,
- a **red** pixel at the top-left,
- a **green** pixel at the top-right,
- a **blue** pixel at the bottom-left.

If not, change the settings at the top of the sketch and upload again:

| What you see | Change |
|---|---|
| The white line zigzags between two rows | `SERPENTINE` (true ↔ false) |
| The white line runs down a side instead of across the top | `COLUMN_MAJOR = true` |
| Red and green are swapped (line is on top) | `FLIP_X = true` |
| The line is along the bottom | `FLIP_Y = true` |

You may need two settings together, such as `COLUMN_MAJOR` and `FLIP_X`.
Change one at a time and check the result. If the colors are wrong (for
example, red appears green), change `GRB` in `FastLED.addLeds` to `RGB`.

## Troubleshooting

- **Nothing lights up:** check the ground chain (Uno GND, − rails, DC jack
  − terminal), that the data wire goes to the panel's input end, that the
  resistor is in c8 and c12, and that the green jumper is on D6.
- **Random flickering or wrong colors:** shorten the data wire, check the
  330 Ω resistor and shared ground, and lower `BRIGHTNESS`.
- **The far end of the panel is dim or orange-tinted:** voltage drop; use
  thicker power wires or also connect power at the output end.
- **The Uno resets when the panel gets bright:** the supply is too weak;
  lower `MAX_MILLIAMPS` or use a larger supply.
