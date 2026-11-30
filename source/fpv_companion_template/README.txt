FPV COMPANION COMPUTER - BLANK TEMPLATE
=======================================

An empty Arduino sketch for a small computer that rides on your Betaflight
quad and talks to it. It already reads the flight controller and writes text on
your OSD. You write your own part in setup() and loop(), like any Arduino
sketch.

  - Reads: attitude (roll / pitch / yaw), sticks and switches, arm state,
    barometer altitude and climb rate, battery voltage and current.
  - Writes: text on your OSD (Betaflight's four "Custom message" elements) and
    the board's RGB LED.
  - Runs on the same board, wiring and Betaflight setup as the FPV Stunt
    Detector in this repository, which is built from this same code.

MIT licensed.


WHAT YOU NEED
-------------
  Everything in the main README.txt: a Waveshare RP2040-Zero, four wires to a
  spare UART on a Betaflight flight controller (2025.12 or newer), MSP switched
  on for that UART at 115200, and Custom messages switched on in the OSD tab.
  Follow its steps 2, 3 and 4 (wiring, Ports tab, OSD tab), and read the power
  warning at the top. One power source at a time.


QUICK START (10 minutes)
------------------------
  1. Install the Arduino IDE, the "Raspberry Pi Pico/RP2040/RP2350" board
     package by Earle F. Philhower, III, and the "Adafruit NeoPixel" library.
     Details: "BUILD IT YOURSELF" in the main README.txt.
  2. Open fpv_companion_template.ino. Board: Waveshare RP2040 Zero.
  3. Press Upload (hold BOOT while plugging the board in if it does not show
     up). Do this on your desk with ONLY the USB-C cable connected.
  4. Wire it to the quad, power the quad from its battery (not the USB-C), and
     look at your goggles: HELLO FPV should appear where you put Custom
     message 1. The board's LED cycles rainbow colours when it is talking to
     the flight controller, and pulses red when it is not.
  5. Delete the HELLO FPV line and start building.

  To see what the flight controller is telling the board, unplug the quad's
  battery, plug ONLY the board's USB-C into your computer, and open the serial
  monitor at 115200 baud. Twice a second it prints a line like:

    [MSP ok] R:1.2 P:-0.4 Y:187 | 82Hz q:0 drop:0 thr:1204 disarm alt:n/a batt:16.20V rc:16

  (Reading the log over USB works on flight controllers that power up from the
  board's power wire. See the main README.)


THE ENTIRE API ON ONE PAGE
--------------------------
Read these any time (they update by themselves):

  roll, pitch, yaw        degrees. Roll + is right wing down. Pitch + is nose
                          DOWN, - is nose UP, and it stops at +-90 (it does not
                          keep counting through a loop). Yaw wraps at 360.
  fcNewAttitude()         true once per new attitude sample (about 80 a second)
  attDt                   seconds between the last two attitude samples
  rc[0] .. rc[15]         stick and switch values, 1000-2000. rc[0] roll,
                          rc[1] pitch, rc[2] yaw, rc[3] throttle, rc[4] AUX1,
                          rc[5] AUX2, rc[6] AUX3 ... (see Betaflight's Receiver
                          tab). rcCount says how many the FC sent.
  throttle                the same as rc[3]
  armed                   true while armed
  justArmed()             true once, the moment it arms
  justDisarmed()          true once, the moment it disarms
  altitude_m, vspeed_mps  barometer altitude and climb rate (m, m/s)
  baroFresh()             false when your FC has no barometer
  battery_V, current_A    battery voltage and current (0 if not reported)
  mAhUsed, rssi           charge used, link strength (0-1023)
  fcLinkOk()              false when the flight controller stops answering
  angleDelta(a, b)        shortest signed angle from b to a, in degrees

Do these:

  osdText(slot, "TEXT")           slot 1-4 = Custom message 1-4, up to 16
                                  characters
  osdTextCentered(slot, "TEXT")   the same, centred on the Configurator's
                                  11-character box
  osdPrintf(slot, "ALT %d M", n)  like printf (%d, %u, %s; whole numbers only)
  osdClear(slot)                  blank a message
  ledColor(r, g, b)               take over the LED (0-255 each)
  ledAuto()                       give the LED back to the status colours
  every(ms, t)                    run something every ms milliseconds:
                                      static unsigned long t;
                                      if (every(500, t)) { ... }

Keep these two lines: fcBegin() in setup(), fcUpdate() in loop().


RULES
-----
  - Never use delay() in loop(). The board must keep reading the flight
    controller. Use every() or millis() timers.
  - Capital letters, digits and simple punctuation are the safe characters for
    the OSD. Betaflight stores 16 characters per message.
  - Each message updates at most about ten times a second. That is plenty.
  - The OSD only shows what you switched on in Betaflight: turn on Custom
    messages 1-4 (whichever you use) and drag them where you want them.
  - It only reads telemetry and writes text. It cannot move your motors or
    servos.
  - The battery readout (battery_V, current_A, mAhUsed, rssi) was added for this
    template and has not been flown as much as the rest. Check the serial
    monitor shows sensible numbers on your quad before you trust a low-battery
    warning.


IDEAS TO GET YOU STARTED
------------------------
  - Spin counter, flip counter, hang-time stopwatch, "UPSIDE DOWN 3.2 S" timer
  - Max altitude and max climb rate of the flight, shown after you land
  - A personal-best board for your favourite trick
  - Low-battery warning in big letters at a voltage you choose
  - A welcome message, flight timer and a "nice flight" message when you land
  - Throttle-slam meter, or "how long have I held full throttle"
  - Pre-flight checklist that nags you until a switch is flipped
  - A game: reach altitude A, then B, then land softly, scored on the OSD
  - Light show: LED colour follows roll and pitch, flashes on arm


USING AN AI CODING ASSISTANT
----------------------------
Paste the whole .ino file into an AI assistant and start with something like:

  "This is an Arduino sketch for a Waveshare RP2040-Zero (arduino-pico core)
   that reads telemetry from a Betaflight flight controller and writes text
   on its OSD. Keep fcBegin() in setup() and fcUpdate() in loop(), never use
   delay(), and put my code only in the 'YOUR CODE' section. Messages are 16
   capital-letter characters. I want it to: <your idea>."

Then compile it, fix what the compiler says (paste the errors back to the AI),
and TEST IT ON THE BENCH WITH PROPELLERS REMOVED before you fly with it.
You are responsible for what your code does.


ADDING MORE TELEMETRY
---------------------
Betaflight can tell the board a lot more over MSP (GPS, motor outputs, raw
sensors, ...). The MSP codes are listed in Betaflight's source, in the file
src/main/msp/msp_protocol.h. To add one, copy what the template already does
for MSP_ANALOG (battery), searching the .ino for "ANALOG":

  1. Add a #define for the command number and a "REQ_" byte array for it.
  2. Request it now and then in fcUpdate(), like the others.
  3. Add a process...() function that reads the reply bytes from pBuf[], and
     call it from parseByte().

Replies bigger than 40 bytes need a bigger pBuf[].
