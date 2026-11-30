                                     |
                                     |
                               #############
                               #############
                               #===========#
              %%%%%%           #===========#           %%%%%%
             %% @@ %%          #===========#          %% @@ %%
             %%   %%#          #===========#          #%%   %%
               %%%%#####       #===========#       #####%%%%
                     ######    #===========#    ######
                         #######===========#######
                            ####===========####
                               #===========#
                               #===========#
                               #===========#
                               #############
                             #################
                             #################
       %%%%%%%               #################               %%%%%%%
       %     %%%  #######################################  %%%     %
       % @@@  %%###########################################%%  @@@ %
       %%    %%##            #################            ##%%    %%
        %%%%%%               #################               %%%%%%
                             #####OOOOOOO#####
                             ####OOO@@@OOO####
                             ####OOO@@@OOO####
                             ####OOOOOOOOO####
                             #######OOO#######

                          FPV STUNT DETECTOR  v1.0
                          ========================
             names your freestyle tricks on the Betaflight OSD


A tiny companion computer for a Betaflight quad. It watches how your quad
moves, recognises 30 freestyle tricks, and prints the name of each one on your
OSD the moment you land it:  BACKFLIP, MATTY FLIP, ORBIT 360, ROCKET 1435 ...

  - One small board (a Waveshare RP2040-Zero) on one spare UART. Four wires.
  - No GPS or extra sensors required.
  - Betaflight draws the text itself ("Custom message" OSD elements), so there
    is nothing to install on your goggles or VTX.

Tested on HDZero digital and on analog, Betaflight 2026.6.2. DJI and Walksnail
should behave the same.

FREE AND OPEN SOURCE (MIT licence). The source code is in the source folder,
along with a blank template for your own companion-computer projects (see
"MAKE YOUR OWN" below).

USE AT YOUR OWN RISK. It only reads telemetry and writes text on your OSD. It
does not control your aircraft, and it comes with no warranty.


**********************************************************************
  WARNING - ONE POWER SOURCE AT A TIME
**********************************************************************
  The board's power wire (5V or 3V3) is connected to the flight controller.
  Never power the quad (battery) and the board's USB-C cable at the same time:
  two power supplies joined together can damage the board, the flight
  controller or your computer's USB port.

    DO NOT plug the board's USB-C into a computer while the quad has a
    battery connected.
    DO NOT connect the quad's battery while the board's USB-C is plugged in.

  To read the serial log: unplug the quad's battery, then plug ONLY the
  board's USB-C into your computer. It powers the board and, through the power
  wire, the flight controller, so you can move the quad by hand and watch the
  output in a serial monitor (115200 baud). This only works if your flight
  controller powers up from that pad.
**********************************************************************


WHAT YOU NEED
-------------
  1. Waveshare RP2040-Zero board.
  2. A Betaflight flight controller with a spare UART, running Betaflight
     2025.12 or newer. Older versions have no Custom messages and will not
     work. Use the matching Betaflight Configurator.
  3. Four short wires (26-30 AWG silicone) and a soldering iron, or JST-SH
     pigtails if your FC has a spare UART plug.
  4. A USB-C cable (to flash the board and to read the log).
  5. Foam tape, a zip tie or a small 3D-printed housing to secure the board.
     Heat shrink is recommended to protect it.
  Optional: a barometer on the flight controller (most have one). DIVE, ROCKET
  PUNCH and BACKWARDS use it when it is there and still work without it.


WHICH FILE DO I FLASH?
----------------------
  stunt_detector_v1.0.uf2            START HERE. Detection is always on.

  stunt_detector_v1.0_aux3_3pos.uf2  On/off with a 3-position switch on AUX3.
                                     OFF in the middle position (about 1500),
                                     ON when the switch is up or down.

  stunt_detector_v1.0_aux3_2pos.uf2  On/off with a 2-position switch on AUX3.
                                     OFF when the switch is high (about 2000),
                                     ON when it is low (about 1000). If it
                                     works the wrong way round, reverse the
                                     channel in your radio.

  The switch files read the AUX 3 channel (the 7th channel in Betaflight's
  Receiver tab). Check that the AUX 3 bar moves when you flip your switch.
  An unassigned channel usually sits at 1500, which the 3-position file reads
  as OFF, so if you are unsure use the plain file.


SETUP
-----
Step 1 - Flash the board

  1. Hold the BOOT button on the RP2040-Zero, plug it into your computer by
     USB, then let go of BOOT. A drive called RPI-RP2 appears.
  2. Drag the .uf2 file onto that drive. The drive disappears and the board
     restarts by itself.

  Flash with ONLY the USB-C cable connected: no battery plugged in, even if
  the board is already wired to the quad.

Step 2 - Wire it (4 wires)

    Board         Wire      Flight controller
    -----------   -------   ------------------------
    3V3 / 5V      red       3V3 / 5V
    GND           black     GND
    GP0 (TX)      white     RX  (of a spare UART)
    GP1 (RX)      yellow    TX  (of the same UART)

  Any 5V (or 3V3) and GND pad on the FC will do. See wiring.png.

Step 3 - Betaflight Ports tab

  On the UART you wired, switch MSP ON and set its baud rate to 115200.
  Click Save.

Step 4 - Betaflight OSD tab

  Switch ON all four Custom messages:
     Custom message 1      the trick name pop-up
     Custom message 2 + 3  one wide message: a scrolling trick list while
                           disarmed and a 3...2...1...LIFTOFF countdown when
                           you arm
     Custom message 4      a "TRICKS: N" counter
  (Messages 2, 3 and 4 are optional.) Click Save.

Step 5 - Betaflight CLI (once)

     set osd_framerate_hz = 30
     save

  This makes the scrolling text smoother. Skipping it breaks nothing.

Step 6 - Place the OSD text

  Betaflight shows each custom message as a small box ("CUSTOM MSG1").

    Message 1    Drag its box to where you want the trick names. The name is
                 centred on the box. Names longer than the box start at its
                 left edge and run a little to the right.
    Messages 2+3 One wide line. Put them on the same row with message 3
                 starting exactly 16 columns after message 2. The countdown is
                 centred in the middle of the pair, so for a centred countdown
                 put message 2's first letter 16 columns left of the screen
                 centre and message 3's first letter on the centre. (The
                 Configurator's Rulers switch marks the centre with a yellow
                 line.)
    Message 4    Anywhere you like.

  Check it in your goggles with the quad powered from its battery (not the
  USB-C) and nudge the boxes until it looks right.

Step 7 - Check it works (PROPELLERS OFF)

  REMOVE THE PROPELLERS before you power or arm the quad on the bench.

  Power the quad from its battery, with the board's USB-C unplugged. While it
  is disarmed you should see the scrolling list of tricks. The board reads the
  flight controller's attitude all the time, so a quick flip of the quad in
  your hand should be announced as a flip.

  Arm it: the 3...2...1...LIFTOFF countdown plays and the list disappears for
  the flight.


STATUS LED
----------
  Rainbow          running and talking to the flight controller
  Pulsing red      no reply from the flight controller
  Dim white        detection is switched off (switch builds)
  Amber pulse      a possible trick is being tracked
  3 green flashes  a trick was landed
  2 red flashes    a trick attempt failed


WHAT YOU SEE ON THE OSD
-----------------------
  A landed trick pops in, stays for about 1.5 seconds, then backspaces away.
  The same trick again within 2.5 seconds counts up: BACKFLIP 2, BACKFLIP 3
  ... (up to 9). Continuous multi-flips and rolls are named DOUBLE, TRIPLE,
  QUAD, PENTA; rolls become CORKSCREW from four. SWITCH means the mirrored
  direction (for example SWITCH ROLL).
  Some tricks show a live counter while you hold them: ORBIT and TRIPPY SPIN
  count degrees; DIVE, UPSIDE DOWN, BACKWARDS and ROCKET count milliseconds.


THE 30 TRICKS
-------------
  BACKFLIP           Nose up and over a full loop, back to level.
  FRONTFLIP          Nose forward and under a full loop, back to level.
  ROLL               A full 360 degree roll, wings level again.
  CORKSCREW          Four or more continuous rolls in one go, moving
                     forward.
  YAW SPIN           A quick flat spin about the vertical axis, at least 270
                     degrees, nearly in place, done in about 1.5 seconds. A
                     casual turn-around does not count.
  INVERTED SPIN      A yaw spin flown upside down.
  TRIPPY SPIN        A yaw spin flown nose-up instead of level, at least 300
                     degrees.
  KNIFE EDGE         Hold the quad on its side (about 90 degrees of bank),
                     level in pitch, low throttle, steadily.
  UPSIDE DOWN!       Hold the quad inverted and still for at least half a
                     second.
  STALL              Punch the throttle, then cut it: nose steeply up,
                     hanging almost still at the top for a moment.
  DIVE               A sustained nose-down, low-throttle fall (needs a
                     barometer to confirm real descent, about 5 m/s).
  TORNADO DIVE       A dive held in a continuous roll, spiralling down.
  ORBIT              A held, banked turn around a subject: a smooth circle
                     of at least 360 degrees with the nose leaning forward.
  SPLIT-S            Half roll to inverted, then half a loop down: you leave
                     heading the other way, lower than you started.
  IMMELMANN          Half a loop up, then half a roll at the top: you leave
                     heading the other way, higher than you started.
  JUICY FLICK        A throttle bump, a quick snap of the nose forward and
                     under (about half a flip), then a slower smooth half
                     roll.
  POWER LOOP         A backflip with the throttle punched through it.
  MATTY FLIP         A frontflip with a throttle punch part-way through.
  FLOP FLIP          Right way up, half a pitch flip to inverted, then
                     straight back to right way up.
  FLIP FLOP          The same with a half roll.
  RUBIKS CUBE        A half pitch flip, a full roll, then another half pitch
                     flip the same way.
  LOOKBACK           A yaw half-turn one way, then straight back to your
                     original heading.
  REVERSE LOOKBACK   A backflip split in two: half a loop, hang inverted for
                     a moment (under about a second), then finish the loop.
  HANG FRONTFLIP     The same with a frontflip. Hang longer than about a
                     second and you get the UPSIDE DOWN! score instead.
  FIGURE 8           Orbit-style lobes of 200-450 degrees flown in
                     alternating directions.
  ROCKET PUNCH       Full throttle (95 percent or more) straight up with the
                     quad level, held for at least half a second.
  VANNY ROLL         Flown low: snap the nose round about 180 degrees fast,
                     then whip a roll the opposite way. A slow turn-around,
                     or a full spin, followed by a roll is not a vanny.
  BACKWARDS          Pitch back (about 9 degrees nose-up or more) and hold
                     it steadily at a medium throttle for at least 1.5
                     seconds. Full throttle is a ROCKET PUNCH instead.
  HANG ROLL          A roll stopped half way, hanging inverted for a beat,
                     then finished the same direction.
  CARTWHEEL          On knife edge, spin about the quad's own vertical axis
                     so it rolls end over end like a wheel. SWITCH CARTWHEEL
                     is the other way round.


TROUBLESHOOTING
---------------
To read the board's log, follow the warning at the top, then open any serial
monitor at 115200 baud. Twice a second it prints a line like:

  [MSP ok] R:1.2 P:-0.4 Y:187.0 | ... | 82Hz q:0 drop:0 thr:1204 ... disarm

  [MSP ok]    the flight controller is answering
  R: P: Y:    roll, pitch, yaw in degrees (tilt the quad: they should move)
  82Hz        attitude updates per second (about 80 is normal)
  thr:        throttle, 1000-2000 (move the stick: it should follow)
  ARMED / disarm   arm state

Every trick prints STARTED, then COMPLETE or FAILED. Lines such as
[HL] near-miss: say why a trick almost counted.

Nothing on the OSD
  - LED pulsing red, or the log says [MSP DEAD - no ATTITUDE reply]: the board
    is not getting answers. Are TX and RX swapped? Is MSP on, at 115200, on
    the UART you wired (Ports tab, then Save)? Is that UART already used by
    the receiver or the VTX? Is the board powered?
  - LED rainbow but no text: are Custom messages 1 to 4 switched on and on
    screen in the OSD tab? Is the rest of your OSD working? Betaflight shows
    "CUSTOM_MSG1" until the board has sent its first text; wait a second
    after power-up.

The name is not where I put it
  - See step 6. Message 1 is centred on its box; long names run to the right.

Tricks are not being detected
  - Switch builds: the log shows DET:on or DET:OFF and the aux: value. If aux:
    does not change when you flip your switch, the switch is not on AUX 3
    (check the Receiver tab). If unsure, use the plain .uf2.
  - Slow, lazy rotations are not tricks. Flips need about 160 degrees per
    second or more and about 270 degrees; yaw spins and vanny rolls are
    deliberately snappy.
  - Nose up should make P in the log go negative and rolling right should make
    R go up. If not, your flight controller orientation is not standard.

Too many false tricks
  - With the quad sitting still the "peak" numbers in the log should be near
    zero. If not, the attitude data is noisy (check gyro and filter settings).

Start over
  - Power the board from USB-C only (see the warning), hold BOOT while
    plugging it in, and drag a .uf2 onto RPI-RP2. Flashing never touches the
    flight controller.


GOOD TO KNOW
------------
  - The detector reads attitude, throttle, arm state and (if present) the
    barometer over MSP. It cannot see GPS position, so a tight orbit around a
    subject and a wide banked turn look the same to it.
  - It was tuned in the Liftoff simulator and on real flights with the camera
    tilted up about 25 degrees (this mostly affects DIVE and UPSIDE DOWN!).
    Different quads and flying styles will see an occasional miss or false
    trigger.
  - Fly legally and safely. Tricks near people, buildings or the ground are
    dangerous.


BUILD IT YOURSELF
-----------------
The .uf2 files in Releases are built from exactly this source. Build it
yourself if your wiring is different, you want another UART or screen layout,
or you want to change a setting.

  1. Install the Arduino IDE (arduino.cc).
  2. File -> Preferences -> "Additional boards manager URLs": add
       https://github.com/earlephilhower/arduino-pico/releases/download/global/package_rp2040_index.json
     Then Tools -> Board -> Boards Manager, search "pico" and install
     "Raspberry Pi Pico/RP2040/RP2350" by Earle F. Philhower, III.
     (v1.0 was built with version 6.1.0.)
  3. Tools -> Manage Libraries: install "Adafruit NeoPixel" (v1.0 used 1.15.5).
  4. Tools -> Board: choose "Waveshare RP2040 Zero" from the Raspberry Pi
     Pico/RP2040 group.
  5. Open source/stunt_detector/stunt_detector.ino and press Upload. If the
     board is not found, hold BOOT while plugging it in. Remember: flash with
     ONLY the USB-C cable connected.

  The SETTINGS block at the top of the file holds the easy changes: how long a
  name stays on screen, your flight controller's OSD rate, the throttle
  channel, the camera uptilt, the serial port and baud rate.

  The three download variants differ in one setting, ENABLE_SWITCH_CH:
     -1  always on (the plain file)
      6  on/off with AUX3. With ENABLE_OFF_MIN 1300 and ENABLE_OFF_MAX 1700
         it is the 3-position file (OFF in the middle). With ENABLE_OFF_MIN 1700
         and ENABLE_OFF_MAX 2100 it is the 2-position file (OFF when high).
  To make one, change those lines in the file before you upload.

  The tuning numbers for every trick are named constants in the "DETECTION
  PARAMETERS" block, and each trick has its own update...() function.


MAKE YOUR OWN COMPANION-COMPUTER PROJECT
----------------------------------------
source/fpv_companion_template/ is a blank Arduino sketch (empty setup() and
loop()) for the same board and wiring. It already talks to the flight
controller, so you can read attitude, sticks, switches, arm state, barometer
and battery, and put your own text on the OSD or colours on the LED.

  Its README.txt lists everything it can do, with ideas and a prompt you can
  paste into an AI coding assistant.


FEEDBACK
--------
Found a trick it gets wrong, or have an idea?
  https://github.com/knifedgefpv/fpv-stunt-detector
  -> Issues (a problem) or Discussions (questions, ideas)
Pull requests are welcome. For a problem report, include your Betaflight
version, your VTX / goggles, which .uf2 you used, the trick you flew, what the
OSD said, and the log lines around it.


LICENSE
-------
MIT licence: free to use, change, share and build on, no warranty. See
LICENSE.txt. The libraries the firmware is built with have their own licences,
listed in THIRD_PARTY_NOTICES.txt.
