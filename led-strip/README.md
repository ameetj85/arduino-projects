# 16 x 16 WS2812B LED panel

An Arduino Nano drives a 256-LED WS2812B pixel panel. It shows an orientation
test at power-up, then a digital clock: the time in amber (12-hour, with no
AM/PM mark), a red bar that fills up once a minute, and the date in blue as
month-day. A DS3231 module keeps the time.

The sketch can also show a round analog clock or a moving message, or cycle
through six effects: rainbow, plasma, fire, green digital rain, scrolling
text and the moving message. See [Choosing what it shows](#choosing-what-it-shows).

## Why a Nano

The panel runs on 5 V, and WS2812B LEDs only reliably see a data signal as
high when it is above about 0.7 × their supply voltage (3.5 V at 5 V). The
classic Nano's ATmega328P has 5 V logic, so its data output drives the panel
directly, with no level shifter. 3.3 V boards often work without one, but not
reliably. This includes the ESP32 and the newer **Nano ESP32**, **Nano 33**
and **Nano RP2040** boards. Use a classic 5 V Nano (ATmega328P), either an
original or a clone.

The Nano plugs straight into the breadboard, so every connection is a short
jumper. An Arduino Uno runs the same sketch with the same pin numbers.

The Nano has 2 KB of RAM; the 256 LEDs use 768 bytes of it. The clock
uses about 66 % of RAM and 50 % of flash.

## Parts

- **Arduino Nano** (ATmega328P, 5 V) with its pin headers soldered on, and a
  USB cable to match its port (Mini-USB on most Nanos; USB-C or Micro-USB on
  some clones).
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
- **DS3231 real-time clock module** (such as the ZS-042) with its backup
  cell, and four male-to-female jumper wires. The clock runs without it, but
  then loses the time whenever the Nano restarts.
- Optional **6 mm 4-leg tactile push button**, used only by the effects.
- Male-to-male jumper wires (green, blue and black are used in the drawing),
  and male jumpers or a matching 3-pin JST SM pigtail for the panel's
  connector.

## Wiring

![Breadboard wiring diagram](wiring.svg)

### How the parts link

The circuit has three separate jobs, and it helps to wire them in this order:

1. **Ground.** Every part must share one ground (0 V reference). The Nano,
   the power supply, the panel and the button all connect to the
   breadboard's ground (−) rails. This is the most important connection:
   WS2812B data is a voltage measured *against ground*, so if the Nano's
   ground is not joined to the panel's, the panel sees random noise instead
   of data.
2. **Panel power.** The supply feeds the panel directly through the
   screw-terminal DC jack and the panel's thick leads. This current (up to
   several amps) never passes through the breadboard or the Nano: breadboard
   contacts are rated for about 1 A, and the Nano can supply only about
   0.5 A from USB. The 1000 µF capacitor sits across the same two terminals
   and absorbs the surge when the supply is switched on and the sudden
   current changes when the LEDs change brightness.
3. **Signals.** Two low-current signals leave the Nano: the **data** line (D6,
   through the 330 Ω resistor, to the panel's DIN) and the **button** line
   (D2, through the button, to ground). The resistor damps ringing on the
   data wire and protects the first LED's input. The DS3231 clock module adds
   two I²C wires, SDA (A4) and SCL (A5), and takes its power from the Nano's
   5V pin, since it needs only a few milliamps.

The Nano itself is powered by its USB cable. Its 5V pin and the supply's 5 V
are never joined; only their grounds are.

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

### Placing the Nano

The Nano straddles the center gap, so each pin gets its own column and the
two rows of pins are not connected to each other.

1. Hold the Nano with its **USB port pointing left**, toward column 1, and
   its components facing up.
2. Push it in so its pins sit in **columns 1 to 15**, one row of pins in
   **row d** and the other in **row h**. Press gently and evenly along both
   sides until the plastic strips of the headers rest on the breadboard.

Each Nano pin is now joined to the free holes in its column: rows a–c for
the top pins, rows i–j for the bottom pins. With the USB port on the left,
the pins land like this:

| Column | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 9 | 10 | 11 | 12 | 13 | 14 | 15 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| Row d (top) | D12 | D11 | D10 | D9 | D8 | D7 | **D6** | D5 | D4 | D3 | **D2** | GND | RST | RX0 | TX1 |
| Row h (bottom) | D13 | 3V3 | REF | A0 | A1 | A2 | A3 | A4 | A5 | A6 | A7 | 5V | RST | **GND** | VIN |

Check this against the labels printed next to the pins on your Nano. Some
clones are laid out a little differently. Always follow the printed labels:
if D6, D2 or GND lands in another column or row, move the matching jumper
below to that pin's column, on the same side of the gap as the pin.

### Step by step

Unplug the USB cable and the 5 V supply before you start.

**Ground**

1. Black jumper: **j14** (Nano GND) to the bottom − rail, column 14.
2. Black jumper: top − rail, column 29, to the bottom − rail, column 29,
   around the right-hand end of the breadboard. This joins both ground rails.

**Data line**

3. Green jumper: **a7** (Nano D6) to **a20**.
4. 330 Ω resistor: one leg in **c20**, the other in **c24**. Resistors have
   no polarity. Column 20 is now the Nano side of the resistor and column 24
   the panel side.
5. Panel 3-pin connector, **green DIN** wire to **a24**.
6. Panel 3-pin connector, **white GND** wire to the top − rail, column 26.
   This ground runs alongside the data wire and gives the data signal a
   clean return path.
7. Panel 3-pin connector, **thin red 5V** wire: leave it unconnected and
   tape over its end so it cannot touch anything. The panel is powered
   through its thick leads instead, and this wire must never reach the Nano.

**Push button (optional)**

8. Push the button across the center gap with its legs in **e17, e19, f17
   and f19**. Each pair of legs that faces across the gap is always
   connected; pressing the button joins column 17 to column 19.
9. Blue jumper: **b11** (Nano D2) to **b17**.
10. Black jumper: **j19** to the bottom − rail, column 19.

The sketch turns on D2's internal pull-up resistor, so D2 reads HIGH until
the button pulls it to ground. If the effects change every moment without
the button being pressed, the button is rotated 90°: turn it a quarter turn.

**DS3231 clock module**

Use four male-to-female jumpers from the module's pins to the bottom half of
the breadboard. Go by the names printed on the module; the pin order varies.

| DS3231 pin | Nano pin | Breadboard hole |
|---|---|---|
| SDA | A4 | j8 |
| SCL | A5 | j9 |
| VCC | 5V | j12 |
| GND | GND | i14 |

Leave the module's other pins (SQW, 32K) unconnected.

**Panel power**

11. Loosen both screws on the DC jack adapter.
12. **+ terminal:** the panel's **thick red** lead and the capacitor's
    **long (+) leg**.
13. **− terminal:** the panel's **thick black or white** lead, the
    capacitor's **short (−) leg** (the side with the stripe), and one end
    of a black jumper.
14. Tighten both screws and tug each wire to check it is held.
15. Plug the other end of that black jumper into the top − rail, column 28.
    This joins the supply's ground to the Nano's ground.

The capacitor is polarized: reversed, it can overheat and burst. Its stripe
and short leg are − and go to the − terminal.

### Before powering up

- Check with a multimeter (continuity or resistance) that the DC jack's +
  and − terminals are **not** shorted.
- Check that the Nano's GND pin, the DC jack's − terminal and the panel's
  white GND wire all show continuity with each other.
- Check that nothing connects the supply's + terminal to the breadboard or
  the Nano. On the bottom half, only the DS3231's VCC wire may be in
  column 12 (the Nano's 5V pin), and column 15 (VIN) must be empty.

Then connect USB, upload the sketch (see [Software](#software)), and plug in
the 5 V supply. Either can be connected first.

### Connection summary

| Wire or part | From | To |
|---|---|---|
| Arduino Nano | Top pins in d1–d15 (D12 … TX1) | Bottom pins in h1–h15 (D13 … VIN); USB end at column 1 |
| Black jumper | j14 (Nano GND) | Bottom − rail, column 14 |
| Black jumper | Top − rail, column 29 | Bottom − rail, column 29 |
| Green jumper | a7 (Nano D6) | a20 |
| 330 Ω resistor | c20 | c24 |
| Panel DIN (green, thin) | Panel 3-pin input | a24 |
| Panel GND (white, thin) | Panel 3-pin input | Top − rail, column 26 |
| Panel 5V (red, thin) | Panel 3-pin input | Not connected; tape over the end |
| Push button | Legs in e17, e19, f17, f19 | Straddles the center gap |
| Blue jumper | b11 (Nano D2) | b17 |
| Black jumper | j19 | Bottom − rail, column 19 |
| Panel 5V (thick red) | Panel input end | DC jack + terminal |
| Panel GND (thick) | Panel input end | DC jack − terminal |
| 1000 µF capacitor | + leg: DC jack + terminal | − leg (stripe): DC jack − terminal |
| Black jumper | DC jack − terminal | Top − rail, column 28 |
| 5 V supply | Wall outlet | DC jack (barrel plug) |
| USB cable | Computer or USB charger | Nano USB port |
| DS3231 SDA | DS3231 SDA pin | j8 (Nano A4) |
| DS3231 SCL | DS3231 SCL pin | j9 (Nano A5) |
| DS3231 VCC | DS3231 VCC pin | j12 (Nano 5V) |
| DS3231 GND | DS3231 GND pin | i14 (Nano GND) |

### Notes on the panel

- The panel has an **input** and an **output** end. Arrows printed on the back
  show the data direction: connect to the end the arrows point *away from*.
  The output end has the same wires; leave them unconnected.
- If your panel has only the 3-pin connector, connect its thin red wire to
  the + terminal and its white wire to the − terminal, run a black jumper
  from the − terminal to the rail as in step 15, and keep `MAX_MILLIAMPS`
  at 2000 or less: thin wires drop voltage at high current.
- **Never power the panel from the Nano's 5V pin.**

Once the sketch is uploaded, the Nano can run without a computer: power its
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
   Daniel Garcia (tested with 3.10) and **RTClib** by Adafruit (tested with
   2.1). Accept the prompt to install Adafruit BusIO too.
2. Open `led-strip.ino` and choose **Tools > Board > Arduino AVR Boards >
   Arduino Nano** and the correct port.
3. Choose **Tools > Processor**. Most clone Nanos, and genuine ones made
   before 2018, need **ATmega328P (Old Bootloader)**; newer genuine Nanos use
   **ATmega328P**. If the upload fails with `not in sync` or
   `programmer is not responding`, switch to the other one.
4. Upload. With arduino-cli:

   ```
   arduino-cli compile -b arduino:avr:nano:cpu=atmega328old --upload -p COM3 .
   ```

   Use `-b arduino:avr:nano` for the newer bootloader.
5. Plug in the 5 V supply. The panel shows the orientation test for four
   seconds, then the clock.

## Setting the clock

- **Automatic:** if the DS3231 is new or its cell is flat, the clock is set
  from the time the sketch was compiled, so it starts several seconds slow.
- **Manual:** open the Serial Monitor at 9600 baud with the "Newline" line
  ending, wait for the orientation test to finish, and send the local time:

  ```
  SET 2026-12-26 15:30:00
  ```

The DS3231 stores UTC and the clock shows US Eastern time, with daylight
saving handled automatically. For another zone, change `STD_OFFSET_SEC` and
`USE_DST` (US daylight saving rules).

**Without a DS3231**, the clock starts from the compile time at every
power-up or reset, so it is wrong after any restart until you send `SET`. It
can also drift by minutes a day, because the Nano's own timer is not accurate.

## Choosing what it shows

Set `SHOW` at the top of the sketch and upload again:

| Value | Shows |
|---|---|
| `SHOW_DIGITAL` | The time and date in digits |
| `SHOW_ANALOG` | A round clock with hands and a red dot for the seconds |
| `SHOW_MESSAGE` | Only the moving message (`ART`) |
| `SHOW_EFFECTS` | All six effects, 20 seconds each; the button skips ahead |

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

- **No port appears when the Nano is plugged in:** most clones use a CH340
  USB chip; install its driver (search for "CH340 driver"). Also try another
  cable: some USB cables carry only power.
- **Upload fails with `not in sync`:** change **Tools > Processor** between
  ATmega328P and ATmega328P (Old Bootloader).
- **The clock shows the wrong time after a restart:** the Serial Monitor
  (9600 baud) says `No DS3231 found` if the module is not detected; check
  SDA to A4, SCL to A5, 5V and GND. If it says the module had lost power,
  replace its cell. Then send `SET`.
- **Nothing lights up:** check the ground chain (Nano GND at j14, both −
  rails and the bridge at column 29, DC jack − terminal). Check that the
  data wire goes to the panel's input end, that the resistor is in c20 and
  c24, and that the green jumper runs from column 7 (D6) to column 20.
- **Random flickering or wrong colors:** shorten the data wire, check the
  330 Ω resistor and shared ground, and lower `BRIGHTNESS`.
- **The far end of the panel is dim or orange-tinted:** voltage drop; use
  thicker power wires or also connect power at the output end.
- **The Nano resets when the panel gets bright:** the supply is too weak;
  lower `MAX_MILLIAMPS` or use a larger supply.
