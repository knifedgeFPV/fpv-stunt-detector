/*
 * FPV COMPANION COMPUTER - BLANK TEMPLATE  v1.0
 *
 * A blank slate for an RP2040-Zero wired to a Betaflight flight controller (4 wires, one spare UART).
 * Everything that talks to the flight controller is already done. You write your own part
 * in setup() and loop() below, the same way you would in any Arduino sketch.
 *
 * Copyright (c) 2026 knifedgeFPV - MIT licence (see LICENSE.txt).
 * https://github.com/knifedgefpv/fpv-stunt-detector     (the FPV Stunt Detector was built from this same plumbing)
 *
 * WHAT YOU GET (all of it updates by itself; just read the variables)
 *
 *   roll, pitch, yaw     degrees. roll: + = rolling right (-180..180). pitch: + = nose DOWN, - = nose UP, but it only
 *                        reaches +-90 (it does not keep counting through a loop). yaw: heading, wraps round at 360.
 *   fcNewAttitude()      true once for every new attitude sample (about 80 per second)
 *   attDt                seconds between the last two attitude samples
 *   rc[0..15], rcCount   stick/switch values 1000-2000: rc[0] roll, rc[1] pitch, rc[2] yaw, rc[3] throttle,
 *                        rc[4] AUX1, rc[5] AUX2, rc[6] AUX3 ...  (check Betaflight's Receiver tab)
 *   throttle             same as rc[3]
 *   armed                true while the quad is armed;  justArmed() / justDisarmed() are true once per change
 *   altitude_m, vspeed_mps, baroFresh()   barometer altitude and climb rate (needs a barometer on your FC)
 *   battery_V, current_A, mAhUsed, rssi   battery voltage, current, charge used, link strength (0-1023)
 *   fcLinkOk()           false if the flight controller has stopped answering
 *
 *   osdText(slot, "TEXT")            show up to 16 characters in Betaflight's Custom message 1-4 (slot 1-4)
 *   osdTextCentered(slot, "TEXT")    the same, centred on the 11-character box the Configurator shows
 *   osdPrintf(slot, "ALT %d M", n)   like printf. Use %d, %u, %s. For decimals use whole numbers, e.g. tenths
 *   osdClear(slot)                   blank a message
 *   ledColor(r, g, b) / ledAuto()    take over the board's RGB LED / give it back to the status colours
 *   every(ms, lastTime)              non-blocking timer, see the examples below
 *   angleDelta(now, before)          shortest signed difference between two angles, in degrees
 *
 * RULES
 *   - Never use delay() in loop(). It stops the telemetry (and can overflow the serial buffer). Use every().
 *   - Messages are 16 characters. CAPITAL LETTERS, digits and simple punctuation are the safe choice.
 *   - Text is sent at most about 10 times a second per message, plenty for Betaflight's OSD.
 *   - Messages must be switched ON in Betaflight's OSD tab, and MSP switched on, at 115200, on your UART
 *     (see README.txt in the main project, steps 3 and 4).
 *   - Unmodified, this template flashes the LED rainbow when it talks to the flight controller (pulsing red
 *     when it does not), prints a status line to the serial monitor (115200 baud) and shows HELLO FPV on
 *     Custom message 1. Use that to check your wiring, then delete the HELLO line and build your thing.
 *
 * Build: Arduino IDE, Raspberry Pi Pico/RP2040 core (Earle Philhower, 6.1.0 was used), board
 *        "Waveshare RP2040 Zero", library "Adafruit NeoPixel". Press Upload (hold BOOT while plugging in
 *        if the board does not show up).
 * Never power the board from the flight controller (5V or 3V3 pad) and from USB at the same time.
 * Not a flight-critical device: it only reads telemetry and writes text. It cannot control your aircraft.
 */

#include <Adafruit_NeoPixel.h>
#include <stdarg.h>

// ---- SETTINGS ----
#define FC_SERIAL     Serial1      // GP0 = TX (to the FC's RX), GP1 = RX (from the FC's TX)
#define FC_BAUD       115200
#define STATUS_LED    1            // 1 = the LED shows the link status until you call ledColor(); 0 = off
#define PRINT_STATUS  1            // 1 = print a status line twice a second to the serial monitor; 0 = quiet
#define LED_PIN       16           // the Waveshare RP2040-Zero's RGB LED

// ---- TELEMETRY (read these in your code; do not write to them) ----
float    roll = 0, pitch = 0, yaw = 0;
float    attDt = 0;
uint16_t rc[16] = {0};
uint8_t  rcCount = 0;
float    throttle = 1000;
bool     armed = false;
float    altitude_m = 0, vspeed_mps = 0;
float    battery_V = 0, current_A = 0;
uint16_t mAhUsed = 0, rssi = 0;


// ==========================================================================================
//   YOUR CODE: setup() and loop()
// ==========================================================================================

void setup() {
  fcBegin();                                   // starts the link to the flight controller. Keep this line.

  // ---- put your setup code here ----
  osdTextCentered(1, "HELLO FPV");             // DELETE ME once you have seen it on your OSD
}

void loop() {
  fcUpdate();                                  // keeps the telemetry and OSD flowing. Keep this line, call it every loop.

  // ---- put your code here ----

  // EXAMPLE 1: show your roll angle in Custom message 2, ten times a second (remove the // to try it)
  // static unsigned long t1;
  // if (every(100, t1)) osdPrintf(2, "ROLL %d", (int)roll);

  // EXAMPLE 2: react the moment you arm or disarm
  // if (justArmed())    osdTextCentered(1, "GO GO GO");
  // if (justDisarmed()) osdTextCentered(1, "LANDED");

  // EXAMPLE 3: do something when AUX3 goes high (a switch on your radio)
  // if (rc[6] > 1700) ledColor(255, 0, 0); else ledAuto();

  // EXAMPLE 4: count full yaw spins (yaw wraps round 360, angleDelta() handles that for you)
  // static float turned = 0, lastYaw = yaw; static int spins = 0;
  // if (fcNewAttitude()) {
  //   turned += angleDelta(yaw, lastYaw);  lastYaw = yaw;
  //   if (fabs(turned) >= 360) { spins++; turned = 0; osdPrintf(2, "SPINS %d", spins); }
  // }

  // EXAMPLE 5: low battery warning (battery_V is 0 until the flight controller answers)
  // if (battery_V > 1 && battery_V < 14.0) osdTextCentered(3, "LAND NOW!"); else osdClear(3);
}


// ==========================================================================================
//   PLUMBING: talking to the flight controller. You can ignore everything below this line.
//   (It is the same MSP and OSD code that runs the FPV Stunt Detector.)
// ==========================================================================================

// ---- MSP TIMING ----
#define REQUEST_HZ        100          // attitude requests per second
#define REQUEST_US        (1000000UL / REQUEST_HZ)
#define MSP_SLOT_US       12000UL      // minimum gap between two commands to the FC (~83 per second)
#define MSPQ_N            24           // command queue depth
#define RC_POLL_MS        100          // sticks and switches, how often
#define STATUS_POLL_MS    200          // arm state
#define ALT_POLL_MS       200          // barometer
#define ANALOG_POLL_MS    500          // battery
#define BARO_STALE_MS     1000         // an altitude older than this is ignored by baroFresh()
#define LINK_TIMEOUT_US   200000UL     // no attitude reply for this long = link lost

// ---- OSD: MSP v2 text to Betaflight's custom messages ----
#define MSP2_SET_TEXT         0x3007
#define MSP2TEXT_CUSTOM_INFO  7        // text type of Custom message 1; messages 2-4 follow
#define OSD_SLOTS             4
#define OSD_FIELD_W           16       // Betaflight stores 16 characters per message
#define OSD_BOX_W             11       // the Configurator draws a custom message as an 11-character box
#define OSD_FRAME_LEN         (9 + 2 + OSD_FIELD_W)
#define OSD_MIN_GAP_MS        100      // one message changes at most this often
#define OSD_RESEND_MS         500      // the text on screen is re-sent this often (covers a dropped frame)
#define OSD_REPEAT_MS         30       // a new text is sent twice, this far apart

// ---- MSP command codes ----
#define MSP_STATUS    101
#define MSP_RC        105
#define MSP_ATTITUDE  108
#define MSP_ALTITUDE  109
#define MSP_ANALOG    110

const uint8_t REQ_ATTITUDE[] = {'$', 'M', '<', 0, 108, 108};
const uint8_t REQ_RC[]       = {'$', 'M', '<', 0, 105, 105};
const uint8_t REQ_STATUS[]   = {'$', 'M', '<', 0, 101, 101};
const uint8_t REQ_ALTITUDE[] = {'$', 'M', '<', 0, 109, 109};
const uint8_t REQ_ANALOG[]   = {'$', 'M', '<', 0, 110, 110};

Adafruit_NeoPixel led(1, LED_PIN, NEO_GRB + NEO_KHZ800);

uint8_t crc8_dvb_s2(uint8_t crc, uint8_t a) {
  crc ^= a;
  for (uint8_t i = 0; i < 8; i++) {
    crc = (crc & 0x80) ? (uint8_t)((crc << 1) ^ 0xD5) : (uint8_t)(crc << 1);
  }
  return crc;
}

uint8_t mspBuild2(uint8_t* out, uint16_t cmd, const uint8_t* payload, uint8_t size) {
  out[0] = '$';
  out[1] = 'X';
  out[2] = '<';
  out[3] = 0;
  out[4] = cmd & 0xFF;
  out[5] = cmd >> 8;
  out[6] = size;
  out[7] = 0;  // size high byte

  uint8_t crc = 0;
  for (uint8_t i = 3; i < 8; i++) crc = crc8_dvb_s2(crc, out[i]);
  for (uint8_t i = 0; i < size; i++) {
    out[8 + i] = payload[i];
    crc = crc8_dvb_s2(crc, payload[i]);
  }
  out[8 + size] = crc;
  return 9 + size;
}

// ---- MSP COMMAND SCHEDULER: the FC needs a short gap between commands ----
struct MspCmd { uint8_t len; bool isAtt; uint8_t d[OSD_FRAME_LEN]; };
static MspCmd        mspQ[MSPQ_N];
static uint8_t       mspQHead = 0, mspQCount = 0;
static unsigned long mspNextSlotUs = 0;
static bool          mspAttQueued = false;
unsigned long        mspDropped = 0;

bool mspEnqueueEx(const uint8_t* d, uint8_t len, bool isAtt) {
  if (mspQCount >= MSPQ_N || len > OSD_FRAME_LEN) { mspDropped++; return false; }
  uint8_t slot = (mspQHead + mspQCount) % MSPQ_N;
  memcpy(mspQ[slot].d, d, len);
  mspQ[slot].len   = len;
  mspQ[slot].isAtt = isAtt;
  mspQCount++;
  return true;
}
bool mspEnqueue(const uint8_t* d, uint8_t len) { return mspEnqueueEx(d, len, false); }

void mspService() {
  if (!mspQCount) return;
  unsigned long nowUs = micros();
  if ((long)(nowUs - mspNextSlotUs) < 0) return;
  MspCmd& c = mspQ[mspQHead];
  FC_SERIAL.write(c.d, c.len);
  if (c.isAtt) mspAttQueued = false;
  mspQHead = (mspQHead + 1) % MSPQ_N;
  mspQCount--;
  mspNextSlotUs = nowUs + MSP_SLOT_US;
}

// ---- OSD TEXT ----
struct OsdSlot {
  char          text[OSD_FIELD_W + 1];   // what you asked for
  char          sent[OSD_FIELD_W + 1];   // what was last sent
  unsigned long lastSendMs;
  unsigned long nextMs;                  // earliest time for the next change to go out
  bool          repeat;                  // send once more shortly after a change
};
static OsdSlot osd[OSD_SLOTS];

static void osdSet(uint8_t slot, const char* src, bool centred) {
  if (slot < 1 || slot > OSD_SLOTS) return;
  char* out = osd[slot - 1].text;
  uint8_t len = 0;
  while (src[len] && len < OSD_FIELD_W) len++;
  int lead = 0;
  if (centred) {
    lead = (OSD_BOX_W - len) / 2;
    if (lead < 0) lead = 0;
    if (lead > OSD_FIELD_W - len) lead = OSD_FIELD_W - len;
  }
  int i = 0;
  for (; i < lead; i++)             out[i] = ' ';
  for (uint8_t j = 0; j < len; j++) out[i++] = src[j];
  for (; i < OSD_FIELD_W; i++)      out[i] = ' ';
  out[OSD_FIELD_W] = '\0';
}

void osdText(uint8_t slot, const char* text)         { osdSet(slot, text, false); }
void osdTextCentered(uint8_t slot, const char* text) { osdSet(slot, text, true); }
void osdClear(uint8_t slot)                          { osdSet(slot, "", false); }

void osdPrintf(uint8_t slot, const char* fmt, ...) {
  char buf[48];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(buf, sizeof(buf), fmt, ap);
  va_end(ap);
  osdSet(slot, buf, false);
}

static void osdSendSlot(uint8_t i) {
  uint8_t p[2 + OSD_FIELD_W];
  p[0] = MSP2TEXT_CUSTOM_INFO + i;     // text type: 7 + slot
  p[1] = OSD_FIELD_W;                  // text length
  for (uint8_t k = 0; k < OSD_FIELD_W; k++) p[2 + k] = (uint8_t)osd[i].text[k];
  uint8_t f[OSD_FRAME_LEN];
  mspBuild2(f, MSP2_SET_TEXT, p, 2 + OSD_FIELD_W);
  mspEnqueue(f, OSD_FRAME_LEN);
}

static void osdService(unsigned long now) {
  for (uint8_t i = 0; i < OSD_SLOTS; i++) {
    OsdSlot& s = osd[i];
    bool changed = memcmp(s.text, s.sent, OSD_FIELD_W) != 0;
    bool due = false;
    if (changed)                                        due = (long)(now - s.nextMs) >= 0;
    else if (s.repeat && now - s.lastSendMs >= OSD_REPEAT_MS) due = true;
    else if (now - s.lastSendMs >= OSD_RESEND_MS)       due = true;
    if (!due) continue;
    s.repeat = changed;                                 // a changed text is sent a second time shortly after
    osdSendSlot(i);
    memcpy(s.sent, s.text, OSD_FIELD_W + 1);
    s.lastSendMs = now;
    s.nextMs = now + OSD_MIN_GAP_MS;
  }
}

// ---- STATUS LED ----
static bool          ledManual = false;
static unsigned long ledAt = 0;
static uint16_t      ledHue = 0;

void ledColor(uint8_t r, uint8_t g, uint8_t b) {
  ledManual = true;
  led.setPixelColor(0, led.Color(r, g, b));
  led.show();
}
void ledAuto() { ledManual = false; }

static void ledService(unsigned long now) {
#if STATUS_LED
  if (ledManual || now - ledAt < 20) return;
  ledAt = now;
  uint32_t c;
  if (!fcLinkOk()) {
    float b = 0.15f + 0.15f * sinf(now / 300.0f);
    c = led.Color((uint8_t)(255 * b), 0, 0);
  } else {
    c = led.gamma32(led.ColorHSV(ledHue, 140, 70));
    ledHue += 150;
  }
  led.setPixelColor(0, c);
  led.show();
#endif
}

// ---- MSP PARSER: MSP v1 replies only ($M>) ----
enum ParseState { WAIT_DOLLAR, WAIT_M, WAIT_DIR, WAIT_SIZE, WAIT_CODE, WAIT_PAYLOAD, WAIT_CRC };
static ParseState pState = WAIT_DOLLAR;
static uint8_t    pSize = 0, pCode = 0, pIdx = 0, pCrc = 0;
static uint8_t    pBuf[40];

static unsigned long lastAttUs = 0, baroAtMs = 0;
static bool          newAtt = false, armedEdgeUp = false, armedEdgeDown = false;
static unsigned int  attSamples = 0;

float angleDelta(float cur, float prev) {
  float d = cur - prev;
  while (d > 180.0f)  d -= 360.0f;
  while (d < -180.0f) d += 360.0f;
  return d;
}

bool fcLinkOk()      { return lastAttUs != 0 && micros() - lastAttUs < LINK_TIMEOUT_US; }
bool fcNewAttitude() { bool r = newAtt; newAtt = false; return r; }
bool justArmed()     { bool r = armedEdgeUp;   armedEdgeUp = false;   return r; }
bool justDisarmed()  { bool r = armedEdgeDown; armedEdgeDown = false; return r; }
bool baroFresh()     { return baroAtMs != 0 && millis() - baroAtMs < BARO_STALE_MS; }

// every(100, t): true once every 100 ms. Declare   static unsigned long t;   next to it.
bool every(unsigned long ms, unsigned long &last) {
  unsigned long now = millis();
  if (now - last >= ms) { last = now; return true; }
  return false;
}

static void processAttitude() {
  int16_t r = (int16_t)(pBuf[0] | (pBuf[1] << 8));
  int16_t p = (int16_t)(pBuf[2] | (pBuf[3] << 8));
  int16_t y = (int16_t)(pBuf[4] | (pBuf[5] << 8));
  unsigned long nowUs = micros();
  if (lastAttUs != 0) {
    float dt = (nowUs - lastAttUs) / 1000000.0f;
    if (dt < 0.004f) return;                 // a duplicate reply
    attDt = dt;
  }
  roll  = r / 10.0f;                         // decidegrees
  pitch = p / 10.0f;
  yaw   = (float)y;                          // whole degrees
  lastAttUs = nowUs;
  newAtt = true;
  attSamples++;
}

static void processRC() {
  uint8_t n = pSize / 2;
  if (n > 16) n = 16;
  if (n > sizeof(pBuf) / 2) n = sizeof(pBuf) / 2;
  for (uint8_t i = 0; i < n; i++) rc[i] = (uint16_t)(pBuf[i * 2] | (pBuf[i * 2 + 1] << 8));
  rcCount = n;
  if (n > 3) throttle = constrain((float)rc[3], 1000.0f, 2000.0f);
}

static void processStatus() {
  bool a = (pBuf[6] & 0x01) != 0;            // the ARM flight-mode bit
  if (a && !armed) armedEdgeUp = true;
  if (!a && armed) armedEdgeDown = true;
  armed = a;
}

static void processAltitude() {
  int32_t a = (int32_t)((uint32_t)pBuf[0] | ((uint32_t)pBuf[1] << 8) | ((uint32_t)pBuf[2] << 16) | ((uint32_t)pBuf[3] << 24));
  int16_t v = (int16_t)((uint16_t)pBuf[4] | ((uint16_t)pBuf[5] << 8));
  altitude_m = a / 100.0f;
  vspeed_mps = v / 100.0f;
  baroAtMs = millis();
}

static void processAnalog() {                // new in the template: not part of the Stunt Detector
  battery_V = pBuf[0] / 10.0f;               // 0.1 V steps
  mAhUsed   = (uint16_t)(pBuf[1] | (pBuf[2] << 8));
  rssi      = (uint16_t)(pBuf[3] | (pBuf[4] << 8));
  current_A = (int16_t)(pBuf[5] | (pBuf[6] << 8)) / 100.0f;
  if (pSize >= 9) battery_V = (uint16_t)(pBuf[7] | (pBuf[8] << 8)) / 100.0f;   // 0.01 V steps, newer Betaflight
}

static void parseByte(uint8_t c) {
  switch (pState) {
    case WAIT_DOLLAR: if (c == '$') pState = WAIT_M; break;
    case WAIT_M:      pState = (c == 'M') ? WAIT_DIR : ((c == '$') ? WAIT_M : WAIT_DOLLAR); break;
    case WAIT_DIR:    pState = (c == '>') ? WAIT_SIZE : WAIT_DOLLAR; break;
    case WAIT_SIZE:   pSize = c; pIdx = 0; pCrc = c; pState = WAIT_CODE; break;
    case WAIT_CODE:   pCode = c; pCrc ^= c; pState = (pSize > 0) ? WAIT_PAYLOAD : WAIT_CRC; break;
    case WAIT_PAYLOAD:
      if (pIdx < sizeof(pBuf)) pBuf[pIdx] = c;
      pCrc ^= c;
      if (++pIdx >= pSize) pState = WAIT_CRC;
      break;
    case WAIT_CRC:
      if (c == pCrc) {
        if      (pCode == MSP_ATTITUDE && pSize == 6)  processAttitude();
        else if (pCode == MSP_RC       && pSize >= 8)  processRC();
        else if (pCode == MSP_STATUS   && pSize >= 10) processStatus();
        else if (pCode == MSP_ALTITUDE && pSize >= 6)  processAltitude();
        else if (pCode == MSP_ANALOG   && pSize >= 7)  processAnalog();
      }
      pState = WAIT_DOLLAR;
      break;
  }
}

// ---- SERIAL MONITOR OUTPUT ----
struct LogBuf : public Print {
  char   buf[260];
  size_t n = 0;
  using Print::write;
  size_t write(uint8_t c) override { if (n < sizeof(buf)) buf[n++] = (char)c; return 1; }
  void out() { if (n) Serial.write((const uint8_t*)buf, n); n = 0; }
};

static void printStatus(unsigned long now) {
#if PRINT_STATUS
  static unsigned long last = 0;
  if (now - last < 500) return;
  last = now;
  LogBuf lb;
  lb.print(fcLinkOk() ? F("[MSP ok] ") : F("[MSP DEAD - no ATTITUDE reply] "));
  lb.print(F("R:")); lb.print(roll, 1);
  lb.print(F(" P:")); lb.print(pitch, 1);
  lb.print(F(" Y:")); lb.print(yaw, 0);
  lb.print(F(" | ")); lb.print(attSamples * 2); lb.print(F("Hz"));
  lb.print(F(" q:")); lb.print(mspQCount);
  lb.print(F(" drop:")); lb.print(mspDropped);
  lb.print(F(" thr:")); lb.print(throttle, 0);
  lb.print(armed ? F(" ARMED") : F(" disarm"));
  if (baroFresh()) { lb.print(F(" alt:")); lb.print(altitude_m, 1); lb.print(F("m vs:")); lb.print(vspeed_mps, 2); }
  else             lb.print(F(" alt:n/a"));
  lb.print(F(" batt:")); lb.print(battery_V, 2); lb.print(F("V rc:")); lb.println(rcCount);
  lb.out();
  attSamples = 0;
#endif
}

// ---- THE TWO CALLS YOUR SKETCH MAKES ----
void fcBegin() {
  Serial.begin(115200);
#if defined(ARDUINO_ARCH_RP2040) && !defined(ARDUINO_ARCH_MBED)
  FC_SERIAL.setFIFOSize(256);
#endif
  FC_SERIAL.begin(FC_BAUD);
  led.begin(); led.clear(); led.show();
  for (uint8_t i = 0; i < OSD_SLOTS; i++) {
    osdClear(i + 1);
    memset(osd[i].sent, 0, sizeof(osd[i].sent));       // force the first send
  }
  delay(300);
  Serial.println(F("FPV companion computer template - talking MSP to the flight controller"));
}

void fcUpdate() {
  while (FC_SERIAL.available()) parseByte(FC_SERIAL.read());

  unsigned long now   = millis();
  unsigned long nowUs = micros();

  static unsigned long nextAttUs = 0, lastRC = 0, lastStat = 0, lastAlt = 0, lastAnalog = 0;
  if ((long)(nowUs - nextAttUs) >= 0) {
    nextAttUs += REQUEST_US;
    if ((long)(nowUs - nextAttUs) > (long)REQUEST_US) nextAttUs = nowUs + REQUEST_US;
    if (!mspAttQueued && mspEnqueueEx(REQ_ATTITUDE, sizeof(REQ_ATTITUDE), true)) mspAttQueued = true;
  }
  if (now - lastRC     >= RC_POLL_MS)     { lastRC = now;     mspEnqueue(REQ_RC, sizeof(REQ_RC)); }
  if (now - lastStat   >= STATUS_POLL_MS) { lastStat = now;   mspEnqueue(REQ_STATUS, sizeof(REQ_STATUS)); }
  if (now - lastAlt    >= ALT_POLL_MS)    { lastAlt = now;    mspEnqueue(REQ_ALTITUDE, sizeof(REQ_ALTITUDE)); }
  if (now - lastAnalog >= ANALOG_POLL_MS) { lastAnalog = now; mspEnqueue(REQ_ANALOG, sizeof(REQ_ANALOG)); }

  osdService(now);
  mspService();
  ledService(now);
  printStatus(now);
}
