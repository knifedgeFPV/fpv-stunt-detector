/*
 * FPV STUNT DETECTOR  v1.0
 *
 * RP2040-Zero add-on for Betaflight. It reads attitude, throttle, arm state and barometer from the
 * flight controller over MSP, recognises 30 freestyle tricks, and writes their names into
 * Betaflight's Custom message 1-4 OSD elements. See README.txt for wiring and setup.
 *
 * Copyright (c) 2026 knifedgeFPV - MIT licence (see LICENSE.txt).
 * https://github.com/knifedgefpv/fpv-stunt-detector
 *
 * Want to build your own companion-computer project instead? Start from ../fpv_companion_template/
 *
 * Build: Arduino IDE, Raspberry Pi Pico/RP2040 core (Earle Philhower, 6.1.0 was used), board
 *        "Waveshare RP2040 Zero", library "Adafruit NeoPixel" (1.15.5 was used). Open this file, press Upload.
 *        The on/off switch variants are chosen by ENABLE_SWITCH_CH / ENABLE_OFF_MIN / ENABLE_OFF_MAX in
 *        SETTINGS below (or by compiler flags):
 *          ENABLE_SWITCH_CH -1                      detection always on (default)
 *          ENABLE_SWITCH_CH 6                       3-position AUX3 switch (off in the middle)
 *          ENABLE_SWITCH_CH 6, ENABLE_OFF_MIN 1700, ENABLE_OFF_MAX 2100   2-position AUX3 switch (off when high)
 *
 * Never power the board from the flight controller (5V or 3V3 pad) and from USB at the same time.
 */

#include <Adafruit_NeoPixel.h>

// ---- SETTINGS ----
#define OSD_FC_HZ          30      // your flight controller's osd_framerate_hz
#define OSD_HOLD_MS        1500    // how long a trick name stays on screen
#define OSD_COMBO_MS       2500    // the same trick again within this shows a count (BACKFLIP 2)
#define OSD_SECONDARY      1       // 0 = trick pop-up only: no scroller, countdown or counter
#define THROTTLE_CH        3       // throttle's index in MSP_RC order (roll, pitch, yaw, throttle, AUX1...)

#ifndef ENABLE_SWITCH_CH
#define ENABLE_SWITCH_CH   -1      // MSP_RC index of the on/off switch channel (6 = AUX3); -1 = always on
#endif
#ifndef ENABLE_OFF_MIN
#define ENABLE_OFF_MIN     1300    // detection is OFF while the switch channel reads between these two
#endif
#ifndef ENABLE_OFF_MAX
#define ENABLE_OFF_MAX     1700    // values: 1300-1700 = middle of a 3-position switch, 1700-2100 = 2-position high
#endif

const float CAMERA_TILT_DEG = 25.0f;   // FPV camera uptilt in degrees: DIVE and UPSIDE DOWN! allow for it

// ---- FC SERIAL PORT ----
#define FC_SERIAL   Serial1
#define FC_BAUD     115200

// ---- TRICK TYPES ----
enum TrickType {
  TRICK_NONE,
  TRICK_BACKFLIP,
  TRICK_FRONTFLIP,
  TRICK_ROLL_LEFT,
  TRICK_ROLL_RIGHT,
  TRICK_YAW_LEFT,
  TRICK_YAW_RIGHT,
  TRICK_SPLIT_S,  // half-loop observer: roll-half first, nose-up (backflip-sense) pitch half
  TRICK_IMMELMANN,  // half-loop observer: pitch-half first, nose-up
  TRICK_JUICY_FLICK,
  TRICK_POWER_LOOP,  // a nose-up flip re-labelled by throttle
  TRICK_MATTY_FLIP,
  TRICK_INV_SPIN_LEFT,
  TRICK_INV_SPIN_RIGHT,
  TRICK_TRIPPY_SPIN_LEFT,
  TRICK_TRIPPY_SPIN_RIGHT,
  TRICK_KNIFE_EDGE,  // hold: roll parked near +/-90
  TRICK_INVERTED_HOLD,  // hold: roll parked near 180
  TRICK_STALL,  // hold: pitch parked near vertical, roll level-ish
  TRICK_DIVE,  // sustained low-throttle descent
  TRICK_ORBIT,  // a sustained banked 360 turn: yaw LEFT (counter-clockwise)
  TRICK_ORBIT_SWITCH,  // same, yaw RIGHT (clockwise)
  TRICK_TORNADO_DIVE,  // a dive held in a continuous roll
  TRICK_FLOP_FLIP,  // pitch: half-loop one way, then the opposite way, back to level
  TRICK_FLIP_FLOP,  // roll: half-roll one way, then the opposite way, back to level
  TRICK_RUBIKS_CUBE,  // pitch half, full roll, pitch half again
  TRICK_LOOKBACK,  // yaw: half-spin one way, then the opposite way, back to heading
  TRICK_REVERSE_LOOKBACK,  // backflip split in two: half loop, a short hold INVERTED
  TRICK_INVERSE_LOOKBACK,  // the same, frontflip direction
  TRICK_FIGURE_8,
  TRICK_ROCKET_PUNCH,  // full throttle, thrust up, held (ms counted)
  TRICK_VANNY_ROLL,
  TRICK_BACKWARDS,  // steady nose-up pitch, calm, held (ms counted)
  TRICK_HANG_ROLL,  // a roll split in two by a short hold inverted, then on the SAME way
  TRICK_CARTWHEEL,  // yaw spin held in a KNIFE EDGE bank
  TRICK_CARTWHEEL_SWITCH  // same, but spin direction opposing the bank
};

const char* trickName(TrickType t) {
  switch (t) {
    case TRICK_BACKFLIP:   return "BACKFLIP";
    case TRICK_FRONTFLIP:  return "FRONTFLIP";
    case TRICK_ROLL_LEFT:  return "SWITCH ROLL";
    case TRICK_ROLL_RIGHT: return "ROLL";
    case TRICK_YAW_LEFT:   return "SWITCH YAW SPIN";
    case TRICK_YAW_RIGHT:  return "YAW SPIN";
    case TRICK_SPLIT_S:        return "SPLIT-S";
    case TRICK_IMMELMANN:      return "IMMELMANN";
    case TRICK_JUICY_FLICK:    return "JUICY FLICK";
    case TRICK_POWER_LOOP:     return "POWER LOOP";
    case TRICK_MATTY_FLIP:     return "MATTY FLIP";
    case TRICK_INV_SPIN_LEFT:  return "INV SWITCH SPIN";
    case TRICK_INV_SPIN_RIGHT: return "INVERTED SPIN";
    case TRICK_TRIPPY_SPIN_LEFT:  return "TRIPPY SPIN";
    case TRICK_TRIPPY_SPIN_RIGHT: return "TRIPPY SPIN";
    case TRICK_KNIFE_EDGE:     return "KNIFE EDGE";
    case TRICK_INVERTED_HOLD:  return "UPSIDE DOWN!";
    case TRICK_STALL:          return "STALL";
    case TRICK_DIVE:           return "DIVE";
    case TRICK_ORBIT:          return "ORBIT";
    case TRICK_ORBIT_SWITCH:   return "SWITCH ORBIT";
    case TRICK_TORNADO_DIVE:   return "TORNADO DIVE";
    case TRICK_FLOP_FLIP:      return "FLOP FLIP";
    case TRICK_FLIP_FLOP:      return "FLIP FLOP";
    case TRICK_RUBIKS_CUBE:    return "RUBIKS CUBE";
    case TRICK_LOOKBACK:       return "LOOKBACK";
    case TRICK_REVERSE_LOOKBACK: return "REVERSE LOOKBACK";
    case TRICK_INVERSE_LOOKBACK: return "HANG FRONTFLIP";
    case TRICK_FIGURE_8:       return "FIGURE 8";
    case TRICK_ROCKET_PUNCH:   return "ROCKET PUNCH";
    case TRICK_VANNY_ROLL:     return "VANNY ROLL";
    case TRICK_BACKWARDS:      return "BACKWARDS";
    case TRICK_HANG_ROLL:      return "HANG ROLL";
    case TRICK_CARTWHEEL:        return "CARTWHEEL";
    case TRICK_CARTWHEEL_SWITCH: return "SWITCH CARTWHEEL";
    default:                   return "NONE";
  }
}

#define LED_PIN               16
#define LED_COUNT             1
Adafruit_NeoPixel led(LED_COUNT, LED_PIN, NEO_GRB + NEO_KHZ800);

// ---- MSP TIMING ----
#define REQUEST_HZ            100          // attitude requests per second
#define REQUEST_US            (1000000UL / REQUEST_HZ)
#define MSP_SLOT_US           12000UL      // minimum gap between two commands to the FC (~83 per second)
#define MSPQ_N                24           // command queue depth (OSD frames are dropped when it is full)
#define RC_POLL_MS            200          // throttle and switch channel, polled this often...
#define RC_POLL_FLIP_MS       100          // ...and this often while a flip is being tracked
#define STATUS_POLL_MS        200          // arm state
#define ALT_POLL_MS           200          // barometer altitude and vertical speed
#define VARIO_STALE_MS        1000         // a vertical speed older than this is ignored

// ---- OSD: MSP v2 text to Betaflight's custom messages ----
#define MSP2_SET_TEXT         0x3007
#define MSP2TEXT_CUSTOM_INFO  7            // text type of Custom message 1; messages 2-4 follow
#define OSD_MSG_INDEX         0            // message used for trick names: 0..3 = Custom message 1..4
#define OSD_MAX_LEN           16           // Betaflight stores 16 characters per message
#define OSD_FIELD_W           16           // characters sent per message
#define OSD_FRAME_LEN         (9 + 2 + OSD_FIELD_W)  // one SET_TEXT frame on the wire
#if OSD_FIELD_W > OSD_MAX_LEN
#error OSD_FIELD_W cannot exceed the 16 characters Betaflight stores per message
#endif

// The Configurator draws a custom message as an 11-character box, and message 1's text is centred on it.
// Messages 2 and 3 sit 16 columns apart and are sent as one 32-column strip, centred as a whole.
#define OSD_BOX_W             11
#define OSD_PAIR_W            (2 * OSD_FIELD_W)

#define OSD_ANIM_FRAME_MS     180          // exit animation: one step this often...
#define OSD_ANIM_COLS         2            // ...erasing this many columns right to left
#define OSD_FRAME_REPEAT_MS   30           // a new text is resent once after this (covers a dropped frame)
#define OSD_REASSERT_MS       250          // the text on screen is resent this often
#define OSD_IDLE_REASSERT_MS  1000         // and while the message is blank

// ---- SECONDARY OSD: messages 2 + 3 (scroller, countdown) and 4 (trick counter) ----
#define OSD_MARQUEE_TARGET_MS 170          // wanted scroll step
#define OSD_MARQUEE_FRAMES    (((OSD_MARQUEE_TARGET_MS * OSD_FC_HZ + 500) / 1000) < 1 ? 1 : \
                               ((OSD_MARQUEE_TARGET_MS * OSD_FC_HZ + 500) / 1000))
#define OSD_MARQUEE_COLS      1            // columns advanced per scroll step
#define OSD_MARQUEE_US        ((OSD_MARQUEE_FRAMES * 1000000UL) / OSD_FC_HZ)
#define OSD_STAT_MS           1000         // "TRICKS: N" refresh period
#define OSD_FLIGHT_BLANK_MS   1000         // in flight, messages 2 and 3 are re-blanked this often
#define OSD_LIFTOFF_STEP_MS   800          // each countdown number (3, 2, 1, LIFTOFF)

#define OSD_MARQUEE_GREETING "WELCOME, FELLOW PILOT! TRY THE FOLLOWING TRICKS ... > "
static const char OSD_MARQUEE_SRC[] =
  OSD_MARQUEE_GREETING
  "BACKFLIP > FRONTFLIP > ROLL > CORKSCREW > YAW SPIN > INVERTED SPIN > TRIPPY SPIN > "
  "KNIFE EDGE > UPSIDE DOWN! > STALL > DIVE > TORNADO DIVE > ORBIT > "
  "SPLIT-S > IMMELMANN > JUICY FLICK > POWER LOOP > MATTY FLIP > "
  "FLOP FLIP > FLIP FLOP > RUBIKS CUBE > LOOKBACK > REVERSE LOOKBACK > HANG FRONTFLIP > FIGURE 8 > ROCKET PUNCH > VANNY ROLL > BACKWARDS > HANG ROLL > CARTWHEEL >      ";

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

// ---- MSP COMMAND SCHEDULER (see MSP_SLOT_US) ----
struct MspCmd { uint8_t len; bool isAtt; uint8_t d[OSD_FRAME_LEN]; };
static MspCmd        mspQ[MSPQ_N];
static uint8_t       mspQHead = 0, mspQCount = 0;
static unsigned long mspNextSlotUs = 0;
static bool          mspAttQueued = false;
unsigned long        mspSent = 0, mspDropped = 0;

bool mspEnqueueEx(const uint8_t* d, uint8_t len, bool isAtt, bool front) {
  if (mspQCount >= MSPQ_N || len > OSD_FRAME_LEN) { mspDropped++; return false; }
  uint8_t slot;
  if (front) { mspQHead = (mspQHead + MSPQ_N - 1) % MSPQ_N; slot = mspQHead; }
  else       { slot = (mspQHead + mspQCount) % MSPQ_N; }
  memcpy(mspQ[slot].d, d, len);
  mspQ[slot].len   = len;
  mspQ[slot].isAtt = isAtt;
  mspQCount++;
  return true;
}
bool mspEnqueue(const uint8_t* d, uint8_t len) { return mspEnqueueEx(d, len, false, false); }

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
  mspSent++;
}

void osdFormat(const char* src, char* out) {
  uint8_t len = 0;
  while (src[len] && len < OSD_FIELD_W) len++;

  int lead = (OSD_BOX_W - len) / 2;
  if (lead < 0) lead = 0;
  if (lead > OSD_FIELD_W - len) lead = OSD_FIELD_W - len;

  int i = 0;
  for (; i < lead; i++)             out[i] = ' ';
  for (uint8_t j = 0; j < len; j++) out[i++] = src[j];
  for (; i < OSD_FIELD_W; i++)      out[i] = ' ';
  out[OSD_FIELD_W] = '\0';
}

unsigned long osdSends = 0;

void osdBuildFrame(uint8_t* out, uint8_t idx, const char* field) {
  uint8_t p[2 + OSD_FIELD_W];
  p[0] = MSP2TEXT_CUSTOM_INFO + idx;  // text type: 7 + slot
  p[1] = OSD_FIELD_W;  // text length
  for (uint8_t i = 0; i < OSD_FIELD_W; i++) p[2 + i] = (uint8_t)field[i];
  mspBuild2(out, MSP2_SET_TEXT, p, 2 + OSD_FIELD_W);
}

void osdSendFieldIdx(uint8_t idx, const char* field) {
  uint8_t f[OSD_FRAME_LEN];
  osdBuildFrame(f, idx, field);
  mspEnqueue(f, OSD_FRAME_LEN);
  osdSends++;
}

void osdSendFieldUrgent(uint8_t idx, const char* field) {
  uint8_t f[OSD_FRAME_LEN];
  osdBuildFrame(f, idx, field);
  mspEnqueueEx(f, OSD_FRAME_LEN, false, true);
  osdSends++;
}

void osdSendField(const char* field) { osdSendFieldIdx(OSD_MSG_INDEX, field); }

void osdSendPair(const char* left, const char* right) {
  if (mspQCount + 2 > MSPQ_N) { mspDropped += 2; return; }
  uint8_t f[OSD_FRAME_LEN];
  osdBuildFrame(f, 1, left);   mspEnqueue(f, OSD_FRAME_LEN);
  osdBuildFrame(f, 2, right);  mspEnqueue(f, OSD_FRAME_LEN);
  osdSends += 2;
}

// ---- OSD STATE MACHINE (non-blocking) ----
enum OSDPhase { OSD_IDLE, OSD_HOLD, OSD_EXIT };

OSDPhase      osdPhase      = OSD_IDLE;
unsigned long osdPhaseAt    = 0;
unsigned long osdReassertAt = 0;
unsigned long osdRepeatAt   = 0;
bool          osdRepeatArmed = false;
bool          osdSticky     = false;

char osdBuf  [OSD_FIELD_W + 1];
char osdField[OSD_FIELD_W + 1];

TrickType     osdComboTrick = TRICK_NONE;
int           osdCombo      = 0;
unsigned long osdComboAt    = 0;

void osdBlank(char* f) {
  for (uint8_t i = 0; i < OSD_FIELD_W; i++) f[i] = ' ';
  f[OSD_FIELD_W] = '\0';
}

void osdPush() {
  osdSendFieldUrgent(OSD_MSG_INDEX, osdBuf);
  osdRepeatArmed = true;
  osdRepeatAt    = millis() + OSD_FRAME_REPEAT_MS;
}

void osdSendClear() {
  osdBlank(osdBuf);
  osdSendField(osdBuf);
  osdPhase = OSD_IDLE;
}

void osdShow(TrickType t) {
  unsigned long now = millis();
  osdSticky = false;

  if (t == osdComboTrick && now - osdComboAt <= OSD_COMBO_MS) osdCombo++;
  else                                                        osdCombo = 1;
  osdComboTrick = t;
  osdComboAt    = now;

  char disp[OSD_FIELD_W + 6];
  if (osdCombo > 1) {
    snprintf(disp, sizeof(disp), "%s %d", trickName(t), osdCombo < 10 ? osdCombo : 9);
  } else {
    strncpy(disp, trickName(t), sizeof(disp) - 1);
    disp[sizeof(disp) - 1] = '\0';
  }
  osdFormat(disp, osdField);

  memcpy(osdBuf, osdField, OSD_FIELD_W + 1);
  osdPush();
  osdPhase   = OSD_HOLD;
  osdPhaseAt = now + OSD_HOLD_MS;
  Serial.print(F("[OSD] ")); Serial.println(disp);
}

void osdShowNamed(const char* name) {
  unsigned long now = millis();
  osdSticky = false;
  osdComboTrick = TRICK_NONE;
  osdFormat(name, osdField);
  memcpy(osdBuf, osdField, OSD_FIELD_W + 1);
  osdPush();
  osdPhase   = OSD_HOLD;
  osdPhaseAt = now + OSD_HOLD_MS;
  Serial.print(F("[OSD] ")); Serial.println(name);
}

void osdShowSticky(const char* text) {
  osdComboTrick = TRICK_NONE;
  osdFormat(text, osdField);
  memcpy(osdBuf, osdField, OSD_FIELD_W + 1);
  osdPush();
  osdPhase   = OSD_HOLD;
  osdSticky  = true;
  Serial.print(F("[OSD] ")); Serial.println(text);
}

void osdEndSticky() {
  if (!osdSticky) return;
  osdSticky  = false;
  osdPhase   = OSD_HOLD;
  osdPhaseAt = millis() + OSD_HOLD_MS;
}

bool osdExitStep() {
  int n = 0;
  for (int i = OSD_FIELD_W - 1; i >= 0 && n < OSD_ANIM_COLS; i--)
    if (osdBuf[i] != ' ') { osdBuf[i] = ' '; n++; }
  return (n == 0);
}

void updateOSD() {
  unsigned long now = millis();

  if (osdRepeatArmed && now >= osdRepeatAt) {
    osdRepeatArmed = false;
    osdSendField(osdBuf);
  }

  if (osdPhase == OSD_HOLD && !osdSticky && now >= osdPhaseAt) {
    osdPhase   = OSD_EXIT;
    osdPhaseAt = now;
  }

  if (osdPhase == OSD_EXIT && now >= osdPhaseAt) {
    osdPhaseAt    = now + OSD_ANIM_FRAME_MS;
    osdReassertAt = now;
    bool done = osdExitStep();
    osdPush();
    if (done) {
      osdBlank(osdBuf);
      osdSendField(osdBuf);
      osdPhase = OSD_IDLE;
      Serial.println(F("[OSD] "));
    } else {
      Serial.print(F("[OSD] ")); Serial.println(osdBuf);
    }
    return;
  }

  unsigned long hb = (osdPhase == OSD_IDLE) ? OSD_IDLE_REASSERT_MS : OSD_REASSERT_MS;
  if (now - osdReassertAt >= hb) {
    osdReassertAt = now;
    osdSendField(osdBuf);
  }
}

// ---- SECONDARY OSD - msg 2/3 marquee + arm countdown, msg 4 trick counter ----
uint16_t osdTrickCount = 0;
bool     osdArmed = false, osdArmedPrev = false;

enum LiftoffPhase { LO_OFF, LO_3, LO_2, LO_1, LO_GO, LO_DONE };
LiftoffPhase  osdLiftoff = LO_OFF;
unsigned long osdLiftoffAt = 0;

void osdPushPair(const char* left, const char* right) {
  char l[OSD_FIELD_W + 1], r[OSD_FIELD_W + 1];
  memcpy(l, left,  OSD_FIELD_W); l[OSD_FIELD_W] = '\0';
  memcpy(r, right, OSD_FIELD_W); r[OSD_FIELD_W] = '\0';
  osdSendPair(l, r);
}

void osdSendPairText(const char* txt) {
  char full[2 * OSD_FIELD_W];
  int n = 0; while (txt[n] && n < 2 * OSD_FIELD_W) n++;
  int pad = (OSD_PAIR_W - n) / 2;
  if (pad < 0) pad = 0;
  if (pad > 2 * OSD_FIELD_W - n) pad = 2 * OSD_FIELD_W - n;
  for (int i = 0; i < 2 * OSD_FIELD_W; i++)
    full[i] = (i >= pad && i < pad + n) ? txt[i - pad] : ' ';
  osdPushPair(full, full + OSD_FIELD_W);
}

void updateSecondaryOSD() {
#if OSD_SECONDARY
  unsigned long now = millis();

  static unsigned long statAt = 0;
  if (now - statAt >= OSD_STAT_MS) {
    statAt = now;
    char t[OSD_FIELD_W + 8], f[OSD_FIELD_W + 1];
    snprintf(t, sizeof(t), "TRICKS: %u", osdTrickCount);
    snprintf(f, sizeof(f), "%-16s", t);
    osdSendFieldIdx(3, f);
  }

  if (osdArmed && !osdArmedPrev) { osdLiftoff = LO_3; osdLiftoffAt = now; }
  if (!osdArmed && osdArmedPrev) { osdLiftoff = LO_OFF; }
  osdArmedPrev = osdArmed;

  if (osdLiftoff != LO_OFF && osdLiftoff != LO_DONE) {
    unsigned long e = now - osdLiftoffAt;
    LiftoffPhase want = (e <     OSD_LIFTOFF_STEP_MS) ? LO_3  :
                        (e < 2 * OSD_LIFTOFF_STEP_MS) ? LO_2  :
                        (e < 3 * OSD_LIFTOFF_STEP_MS) ? LO_1  :
                        (e < 5 * OSD_LIFTOFF_STEP_MS) ? LO_GO : LO_DONE;
    static unsigned long loAt = 0;
    if (want != osdLiftoff || now - loAt >= 250) {
      osdLiftoff = want; loAt = now;
      osdSendPairText(want == LO_3 ? "3 ..." : want == LO_2 ? "2 ..." :
                      want == LO_1 ? "1 ..." : want == LO_GO ? "LIFTOFF!" : "");
    }
    return;
  }
  if (osdArmed) {
    static unsigned long fbAt = 0;
    if (now - fbAt >= OSD_FLIGHT_BLANK_MS) {
      fbAt = now;
      osdSendPairText("");
    }
    return;
  }

  static const int  srcLen = sizeof(OSD_MARQUEE_SRC) - 1;
  static int        pos = 0;
  static unsigned long mqAtUs = 0;
  unsigned long nowUs = micros();
  if ((long)(nowUs - mqAtUs) >= 0) {
    mqAtUs += OSD_MARQUEE_US;
    if ((long)(nowUs - mqAtUs) > (long)OSD_MARQUEE_US) mqAtUs = nowUs + OSD_MARQUEE_US;
    char l[OSD_FIELD_W + 1], r[OSD_FIELD_W + 1];
    for (int i = 0; i < OSD_FIELD_W; i++) {
      l[i] = OSD_MARQUEE_SRC[(pos + i) % srcLen];
      r[i] = OSD_MARQUEE_SRC[(pos + OSD_FIELD_W + i) % srcLen];
    }
    l[OSD_FIELD_W] = r[OSD_FIELD_W] = '\0';
    osdPushPair(l, r);
    pos = (pos + OSD_MARQUEE_COLS) % srcLen;
  }
#endif
}

// ---- DETECTION PARAMETERS ----
const float         FLIP_ENTRY_RATE   = 160.0f;
const float         FLIP_SUSTAIN_RATE =  60.0f;
const float         FLIP_MIN_DEG      = 270.0f;
const unsigned long FLIP_COMPLETE_MS  =   600;
const float         FLIP_FALLBACK_DEG = 200.0f;
const unsigned long FLIP_DROP_MS      =   250;

const float         FLIP_INVERT_UPZ    = -0.5f;
const float         FLIP_DIR_DOMINANCE = 0.65f;

const float         ROLL_ENTRY_RATE   = 150.0f;
const float         ROLL_MIN_DEG      = 270.0f;
const float         ROLL_MAX_DEG      = 1080.0f;

const float         YAW_ENTRY_RATE    = 120.0f;
const float         YAW_MIN_DEG       = 270.0f;
const float         YAW_MAX_DEG       = 1440.0f;
const unsigned long YAW_MAX_MS        =  1550;
const float         YAW_MIN_PEAK      =   350.0f;
const float         YAW_MIN_MEAN      =   215.0f;
const float         YAW_FAST_RATE     =   200.0f;

const float         AXIS_DOMINANCE    =   1.3f;
const float         DIR_CONSISTENCY   =   0.65f;
const float         YAW_FAST_FRAC     =   0.60f;
const float         NET_MIN_FRAC      =   0.70f;
const unsigned long STALL_MS          =    300;
const float         GIMBAL_ZONE_DEG   =   70.0f;
const float         MIN_SAMPLE_DT     =  0.004f;  // replies closer than this are duplicates
const float         MAX_SAMPLE_DT     =  0.100f;  // a gap longer than this restarts the estimator
const unsigned long TRICK_TIMEOUT_MS  =   4000;
const unsigned long COOLDOWN_MS       =    350;
const unsigned long HOLD_SUPPRESS_MS  =   1500;

#define HL_YAW_SIGN  1  // +1: yaw increases clockwise (Betaflight)
const float         HL_MIN_STEP_RATE   =   40.0f;
const float         HL_MIN_STEP_RATE_OPEN = 22.0f;
const float         HL_DEAD_SETTLE_MS  =  120.0f;
const float         HL_DUD_SETTLE_MS   =  200.0f;
const float         HL_QUIET_RATE      =   90.0f;
const unsigned long HL_ARM_QUIET_MS    =     60;
const float         HL_STRONG_FLOOR    =  100.0f;
const float         HL_STRONG_DYAW     =  150.0f;
const unsigned long HL_ARM_WINDOW_MS   =    450;
const float         HL_START_RATE      =  140.0f;
const float         HL_HALF_MIN_DEG    =  125.0f;
const float         HL_HALF_MAX_DEG    =  270.0f;
const float         HL_HALF_MIN_DEG_JUICY =  90.0f;
const float         HL_JUICY_MAX_T90P  = 250.0f;
const float         HL_JUICY_MIN_DYAW  =  75.0f;
const float         HL_UPRIGHT_ROLL    =   75.0f;
const float         HL_INVERT_ROLL     =  120.0f;
const float         HL_LEVEL_PITCH     =   65.0f;
const float         HL_YAW_TOL_DEG     =   80.0f;
const float         HL_DIR_FRAC        =    0.65f;
const float         HL_ORDER_MARGIN_MS =    50.0f;
const unsigned long HL_SETTLE_MS       =     50;
const unsigned long HL_GAP_MS          =    650;
const unsigned long HL_MAX_MS          =   3500;
const unsigned long HL_GAP_MS_IMMELMANN =  700;

const float         POWERLOOP_THROTTLE = 1600.0f;
const float         POWERLOOP_RISE     =  120.0f;
const float         POWERLOOP_SLOW_RATE =  220.0f;
const float         POWERLOOP_SLOW_THR  =  1250.0f;
const int           POWERLOOP_MIN_RC   =      2;
const float         POWERLOOP_MAX_RATE =    350.0f;
const unsigned long POWERLOOP_PRE_MS   =   1500;
const unsigned long POWERLOOP_BASE_MS  =   2000;
const float         POWERLOOP_ENTRY_RATE = 40.0f;
const unsigned long POWERLOOP_ARM_MS  =    300;

const float         MATTY_HALF_DEG   = FLIP_MIN_DEG / 2.0f;
const float         MATTY_CUT_MAX    = 1250.0f;
const float         MATTY_REBOUND    =  400.0f;
const float         MATTY_CATCH_RISE =  300.0f;

const float         INVYAW_MIN_FRAC    =    0.7f;

const float         TRIPPY_PITCH_MIN     =   40.0f;
const unsigned long TRIPPY_GAP_MS        = 2500;
const unsigned long TRIPPY_END_GAP_MS    =  800;
const float         TRIPPY_MIN_DEG       =  300.0f;
const float         TRIPPY_SHOW_DEG      =  300.0f;
const unsigned long TRIPPY_EXIT_COOLDOWN_MS = 1200;

const float         HOLD_QUIET_RATE    =   60.0f;
const float         HOLD_LEVEL_PITCH   =   25.0f;
const float         KNIFE_ROLL_MIN     =   70.0f;
const float         KNIFE_LEVEL_PITCH  =   40.0f;
const float         KNIFE_ROLL_MAX     =  110.0f;
const unsigned long KNIFE_HOLD_MS      =    250;
const float         KNIFE_THR_MAX      = 1300.0f;
const float         INVERTED_ROLL_MIN  =  150.0f;
const unsigned long INVERTED_HOLD_MS   =    500;
const float         HOLD_FIXED_TOL     =   20.0f;

const float         STALL_PITCH_MIN    =   20.0f;
const float         STALL_LEVEL_ROLL   =   50.0f;
const unsigned long STALL_HOLD_MS      =    400;
const float         STALL_PUNCH_THR    = 1700.0f;
const unsigned long STALL_PUNCH_MS     =   3000;
const float         STALL_THR_MAX      = 1300.0f;

const float         DIVE_THR_MAX        = 1150.0f;
const float         DIVE_MIN_PITCH_DOWN =   60.0f;
const float         DIVE_SUSTAIN_PITCH_DOWN = 45.0f;
const float         DIVE_THR_SUSTAIN      = 1550.0f;
const unsigned long DIVE_GAP_MS     =    300;
const unsigned long DIVE_MIN_MS     =   1000;
const unsigned long DIVE_KNIFE_COOLDOWN_MS = 2000;
const unsigned long DIVE_STALL_PRIME_MS = 6000;

const float         TORNADO_ROLL_RATE_MIN = 110.0f;
const unsigned long TORNADO_GAP_MS        = 1200;
const unsigned long TORNADO_WRONG_DIR_MS  =  500;
const float         TORNADO_REV_DEG       =  360.0f;
const unsigned long TORNADO_MAX_REV_MS    = 10000;

const unsigned long TORNADO_SUPPRESS_MS = 400;

const unsigned long TORNADO_DIVE_SETTLE_MS = 400;
const unsigned long TORNADO_AFTER_MS = 1000;

const float TORNADO_THR_MAX = DIVE_THR_MAX;

const int           ORB_EARLY_FAIL_TOL = 2;
const float         ORB_DEP_YAWFRAC    =   0.4f;
const float         ORB_DEP_MS         = 800.0f;
const unsigned long ORB_DEP_LOCK_MS    = 4000;
const float         ORB_REF_DECAY      =   0.01f;
const float         ORB_MAX_VARIO      =   3.5f;
const float         ORB_VARIO_MS       = 1200.0f;
const float         ORB_EXIT_RATE      = 200.0f;
const float         ORB_EXIT_MS        = 150.0f;
const float         ORB_RQ_YAWFRAC     =   0.4f;
const float         ORB_RQ_PITCH       =  15.0f;
const unsigned long ORB_RQ_MS          = 2500;
const float         ORB_LAP_DEG        =  360.0f;
const float         ORB_SHOW_DEG       =  360.0f;
const float         ORB_YAW_KILL_DEG   =   90.0f;
const float         ORB_MIN_RATE       =   30.0f;
const float         ORB_MIN_MEAN_RATE  =   50.0f;
const float         ORB_MIN_TURN_FRAC  =    0.70f;
const float         ORB_MAX_RATE       =  110.0f;
const float         ORB_MAX_RATE_SUSTAINED = 150.0f;
const float         ORB_MAX_OTHER      =  120.0f;
const float         ORB_MIN_BANK       =   10.0f;
const int           ORB_FLAT_STREAK_LAPS = 2;
const float         ORB_MIN_BANK_FLOOR =    1.5f;
const float         ORB_BANK_CONSIST   =   0.65f;
const float         ORB_SIDE_DEADZONE  =    1.0f;
const float         ORB_MAX_RATE_CV    =   0.40f;
const float         ORB_SOFT_RATE_CV   =   0.35f;
const float         ORB_OVAL_PEAK_RATIO =  1.9f;
const float         ORB_OVAL_BANK_SD   =  15.0f;
const float         ORB_CV_MIN_TURN_S  =   2.5f;
const float         ORB_MIN_PITCH      =   10.0f;
const float         ORB_MIN_THROTTLE   = 1200.0f;
const float         ORB_MAX_PITCH      =   65.0f;
const float         ORB_MAX_ROLL       =   80.0f;
const unsigned long ORB_GAP_MS         =   2000;
const unsigned long ORB_END_GAP_MS     =   2500;
#define ORB_THR_HIST_N 24
const float         ORB_THR_HIST_S     =    0.25f;
const float         ORB_THR_DEV        =   90.0f;
const float         ORB_THR_DEV_MS     =  600.0f;
const unsigned long ORB_THR_LOCKOUT_MS = 9000;
const unsigned long ORB_MAX_LAP_MS     =   9000;
const unsigned long ORBIT_EXIT_COOLDOWN_MS = 1200;
const unsigned long ORB_WRONG_DIR_MS   =    250;

// ---- RATE SMOOTHING ----
#define SMOOTH_MAX       8
#define SMOOTH_WINDOW_S  0.045f

struct RateSmooth {
  float d[SMOOTH_MAX], t[SMOOTH_MAX];
  int   start, count;

  void reset() { start = 0; count = 0; }

  float push(float delta, float dt) {
    if (count == SMOOTH_MAX) { start = (start + 1) % SMOOTH_MAX; count--; }
    int i = (start + count) % SMOOTH_MAX;
    d[i] = delta; t[i] = dt; count++;
    float sT = 0;
    for (int k = 0; k < count; k++) sT += t[(start + k) % SMOOTH_MAX];
    while (count > 1 && (sT - t[start]) >= SMOOTH_WINDOW_S) {
      sT -= t[start];
      start = (start + 1) % SMOOTH_MAX; count--;
    }
    float sD = 0;
    for (int k = 0; k < count; k++) sD += d[(start + k) % SMOOTH_MAX];
    return (sT > 0.0005f) ? constrain(sD / sT, -2000.0f, 2000.0f) : 0.0f;
  }
} smoothRoll, smoothPitch, smoothYaw;

// ---- TRICK STATE ----
enum TrickCategory { CAT_NONE, CAT_FLIP, CAT_ROLL, CAT_YAW };

float          throttle = 1000.0f;
unsigned long  lastHighThrottleMs = 0;
float          varioMps  = 0.0f;
long           altCmEst  = 0;
unsigned long  varioAtMs = 0;
unsigned int   varioSeq  = 0;
bool varioFresh(unsigned long nowMs) { return varioAtMs != 0 && (nowMs - varioAtMs) < VARIO_STALE_MS; }

unsigned int   rcSeq    = 0;
uint16_t       rcRaw[4] = {0, 0, 0, 0};

#define RC_HIST_N 26
struct RcSample { unsigned long ms; float v; } rcHist[RC_HIST_N];
int rcHistHead = 0, rcHistCount = 0;
void rcHistPush(unsigned long ms, float v) {
  rcHist[rcHistHead].ms = ms;  rcHist[rcHistHead].v = v;
  rcHistHead = (rcHistHead + 1) % RC_HIST_N;
  if (rcHistCount < RC_HIST_N) rcHistCount++;
}

static bool thrContext(unsigned long startMs, float &base, float &prePeak) {
  float sum = 0; int n = 0, nPre = 0;
  prePeak = 0;
  for (int i = 0; i < rcHistCount; i++) {
    long age = (long)(startMs - rcHist[i].ms);
    if (age < 0) continue;
    if ((unsigned long)age <= POWERLOOP_PRE_MS) {
      if (nPre == 0 || rcHist[i].v > prePeak) prePeak = rcHist[i].v;
      nPre++;
    } else if ((unsigned long)age <= POWERLOOP_PRE_MS + POWERLOOP_BASE_MS) {
      sum += rcHist[i].v; n++;
    }
  }
  base = n ? sum / n : 0.0f;
  return (n >= 3 && nPre >= 2);
}

struct TrickState {
  bool          active;
  TrickType     type;
  TrickCategory category;
  float         flipSustainedMs;
  unsigned long flipDropStartMs;
  bool          flipInDrop;
  float         accumulated;
  float         flipDegNeg;
  float         flipMinUpZ;
  float         flipDegPos;
  float         netAngle;
  float         yawFastMs;
  float         peakRate;
  bool          lowActive;
  unsigned long lowSinceMs;
  float         lastAngle;
  unsigned long startMs;
  unsigned long lastCompletedMs;
  int           posSamples;
  int           negSamples;
  float         thrSum;
  int           thrN;
  float         thrSumFirst, thrSumSecond;
  int           thrNFirst, thrNSecond;
  float         thrPeak, thrDipMin, thrRebound;
  unsigned int  rcSeqSeen;
  int           invSamples;
  int           totSamples;
} trick;

TrickType     lastCompletedType = TRICK_NONE;

TrickType     lastMsType = TRICK_NONE;

unsigned long basicCompletedMs = 0;
unsigned long basicCompletedStartMs = 0;
unsigned long tornadoEndedMs = 0;
float         tornadoRunMs = 0;
bool          rollRunPending = false;

bool          plCandActive  = false;
unsigned long plCandStartMs = 0;

void resetTrick() {
  trick.active          = false;
  trick.type            = TRICK_NONE;
  trick.category        = CAT_NONE;
  trick.flipSustainedMs = 0;
  trick.flipDropStartMs = 0;
  trick.flipInDrop      = false;
  trick.accumulated     = 0;
  trick.flipDegNeg      = 0;
  trick.flipDegPos      = 0;
  trick.flipMinUpZ      = 1.0f;
  trick.peakRate        = 0;
  trick.yawFastMs       = 0;
  trick.netAngle        = 0;
  trick.lowActive       = false;
  trick.lowSinceMs      = 0;
  trick.lastAngle       = 0;
  trick.startMs         = 0;
  trick.posSamples      = 0;
  trick.negSamples      = 0;
  trick.thrSum          = 0;
  trick.thrN            = 0;
  trick.thrSumFirst     = 0;  trick.thrSumSecond = 0;
  trick.thrNFirst       = 0;  trick.thrNSecond   = 0;
  trick.thrPeak         = 0;  trick.thrDipMin    = 0;  trick.thrRebound = 0;
  trick.rcSeqSeen       = rcSeq;
  trick.invSamples      = 0;
  trick.totSamples      = 0;
}

// ---- LED ----
// Rainbow = running. Pulsing red = no reply from the flight controller. Dim white = detection switched off.
// Amber pulse = a trick is being tracked. 3 green flashes = trick landed, 2 red flashes = trick failed.
bool mspLinkOk();
bool detectionOn();

float         hue     = 0.0f;
unsigned long lastLED = 0;

struct {
  uint8_t       r, g, b;
  int           togglesLeft;
  uint16_t      onMs;
  unsigned long nextAt;
  bool          lit;
} ledFx = {0, 0, 0, 0, 0, 0, false};

uint32_t hsvToRgb(float h, float v) {
  float s=1,c=v*s,x=c*(1-fabs(fmod(h/60.0f,2)-1)),m=v-c;
  float r=0,g=0,b=0;
  if      (h <  60) { r=c; g=x; }
  else if (h < 120) { r=x; g=c; }
  else if (h < 180) { g=c; b=x; }
  else if (h < 240) { g=x; b=c; }
  else if (h < 300) { r=x; b=c; }
  else              { r=c; b=x; }
  return led.Color((uint8_t)((r+m)*255),(uint8_t)((g+m)*255),(uint8_t)((b+m)*255));
}

void flashLED(uint8_t r, uint8_t g, uint8_t b, int flashes, int onMs) {
  ledFx.r = r; ledFx.g = g; ledFx.b = b;
  ledFx.onMs = onMs;
  ledFx.togglesLeft = flashes * 2;
  ledFx.nextAt = millis();
  ledFx.lit = false;
}

void ledLanded() { flashLED(0, 200, 0, 3, 120); }
void ledFailed() { flashLED(200, 0, 0, 2, 120); }

void updateLED() {
  unsigned long now = millis();

  if (ledFx.togglesLeft > 0) {
    if (now < ledFx.nextAt) return;
    ledFx.lit = !ledFx.lit;
    led.setPixelColor(0, ledFx.lit ? led.Color(ledFx.r, ledFx.g, ledFx.b)
                                   : led.Color(0, 0, 0));
    led.show();
    ledFx.nextAt = now + (ledFx.lit ? ledFx.onMs : 60);
    ledFx.togglesLeft--;
    return;
  }

  if (now - lastLED < 20) return;
  lastLED = now;
  uint32_t colour;
  if (!mspLinkOk()) {
    float b = 0.15f + 0.15f * sinf(now / 300.0f);
    colour = led.Color((uint8_t)(255 * b), 0, 0);
  } else if (!detectionOn()) {
    colour = led.Color(25, 25, 25);
  } else if (trick.active) {
    float b = 0.25f + 0.2f * sinf(now / 120.0f);
    colour = led.Color((uint8_t)(255 * b), (uint8_t)(160 * b), 0);
  } else {
    colour = hsvToRgb(hue, 0.2f);
    hue += 0.8f;
    if (hue >= 360.0f) hue = 0.0f;
  }
  led.setPixelColor(0, colour);
  led.show();
}

// ---- SERIAL MONITOR OUTPUT ----
struct LogBuf : public Print {
  char   buf[340];
  size_t n = 0;
  using Print::write;
  size_t write(uint8_t c) override { if (n < sizeof(buf)) buf[n++] = (char)c; return 1; }
  void out() { if (n) Serial.write((const uint8_t*)buf, n); n = 0; }
};

void printStart(TrickType t, float rate) {
  LogBuf lb;
  lb.print(F("\xF0\x9F\x9F\xA1 STARTED   ")); lb.print(trickName(t));
  lb.print(F("  (")); lb.print(rate, 0); lb.println(F(" deg/s)"));
  lb.out();
}

void printFail(TrickType t, const char* reason, float deg, float peak) {
  LogBuf lb;
  lb.print(F("\xF0\x9F\x94\xB4 FAILED    ")); lb.print(trickName(t));
  lb.print(F("  (")); lb.print(reason);
  lb.print(F(", rotated ")); lb.print(deg, 0);
  lb.print(F(" deg, peak ")); lb.print(peak, 0); lb.println(F(" deg/s)"));
  lb.out();
}

void printCompleteNamed(const char* name, unsigned long elapsed, float deg, float peak) {
  LogBuf lb;
  lb.println(F("============================================"));
  lb.print(F("\xF0\x9F\x9F\xA2 COMPLETE  ")); lb.println(name);
  lb.print(F("  Duration ")); lb.print(elapsed);
  lb.print(F(" ms   Rotation ")); lb.print(deg, 0);
  lb.print(F(" deg   Peak ")); lb.print(peak, 0); lb.println(F(" deg/s"));
  lb.println(F("============================================"));
  lb.out();
}

void printComplete(TrickType t, unsigned long elapsed, float deg, float peak) {
  lastCompletedType = t;
  printCompleteNamed(trickName(t), elapsed, deg, peak);
}

void printStreakTakeback(int count, const char* name) {
  LogBuf lb;
  lb.print(F("[STREAK] takeback ")); lb.print(count); lb.print(F(" ")); lb.println(name);
  lb.out();
}

// A compound trick (flip-flop, split-S, vanny...) takes back what its own parts already counted, then announces itself.
void announceTrick(TrickType t, unsigned long openMs, unsigned long nowMs, float degrees, float peakRate) {
  resetTrick();
  trick.lastCompletedMs = nowMs;  lastMsType = t;
  basicCompletedStartMs = openMs;  basicCompletedMs = nowMs;
  osdTrickCount++;
  osdShow(t);
  ledLanded();
  printComplete(t, nowMs - openMs, degrees, peakRate);
}

static void retractLastCompletion(unsigned long sinceMs) {
  if (trick.lastCompletedMs >= sinceMs && osdTrickCount > 0) {
    osdTrickCount--;
    if (lastMsType != TRICK_NONE) printStreakTakeback(1, trickName(lastMsType));
  }
}

// ---- ATTITUDE & RATES ----
float roll=0, pitch=0, yaw=0;
float s_roll=0, s_pitch=0, s_yaw=0;
float last_roll=0, last_pitch=0, last_yaw=0;
unsigned long last_us = 0;

float angleDelta(float cur, float prev) {
  float d = cur - prev;
  if (d >  180.0f) d -= 360.0f;
  if (d < -180.0f) d += 360.0f;
  return d;
}

// ---- TRICK DETECTION STATE MACHINE ----

bool detectEntry(TrickType &type, int &cat, float &rate) {
  float aR = fabs(s_roll), aP = fabs(s_pitch), aY = fabs(s_yaw);

  if (aP > FLIP_ENTRY_RATE && aP > aR * AXIS_DOMINANCE && aP > aY * AXIS_DOMINANCE) {
    type = (s_pitch < 0) ? TRICK_BACKFLIP : TRICK_FRONTFLIP;
    cat  = CAT_FLIP;  rate = aP;  return true;
  }
  if (aR > ROLL_ENTRY_RATE && aR > aP * AXIS_DOMINANCE && aR > aY * AXIS_DOMINANCE) {
    type = (s_roll > 0) ? TRICK_ROLL_RIGHT : TRICK_ROLL_LEFT;
    cat  = CAT_ROLL;  rate = aR;  return true;
  }
  if (aY > YAW_ENTRY_RATE && aY > aP * AXIS_DOMINANCE && aY > aR * AXIS_DOMINANCE) {
    type = (s_yaw > 0) ? TRICK_YAW_RIGHT : TRICK_YAW_LEFT;
    cat  = CAT_YAW;   rate = aY;  return true;
  }
  return false;
}

void armTrick(TrickType type, int cat, float rate, unsigned long nowMs) {
  resetTrick();
  trick.active    = true;
  trick.type      = type;
  trick.category  = (TrickCategory)cat;
  trick.startMs   = nowMs;
  trick.peakRate  = rate;
  trick.lastAngle = (cat == CAT_ROLL) ? roll : yaw;
  printStart(type, rate);
}

struct OrbitObs {
  bool          active;
  int           dir;
  unsigned long lapStartMs, lastGoodMs;
  float         acc;
  float         bankAbsT, bankT, posT, negT;
  float         pitchSumT;
  float         rollSumT, rollSqT, rateMaxT;
  float         turnT, rateSumT, rateSqT;
  bool          unevenLap;
  float         thrSumT, thrT;
  float         totalDeg;
  bool          showing;
  int           lastShownDeg;
  unsigned long lastShowMs;
  float         prevYaw;
  bool          havePrev;
  float         wrongDirMs;
  float         thrHist[ORB_THR_HIST_N];
  int           thrHistHead, thrHistCount;
  float         thrBucketSum, thrBucketT;
  bool          thrDevNow;
  float         thrOlderMean;
  float         lockoutThrRef;
  float         thrSlow;
  float         thrDevMs;
  unsigned long startLockoutMs;
  float         pitHist[ORB_THR_HIST_N], yawHist[ORB_THR_HIST_N];
  float         pitBSum, yawBSum;
  bool          depNow;  float depMs;  const char* depWhy;
  float         refYaw;
  float         vsMs;
  float         hotMs;
  bool          pending;  unsigned long pendStartMs, trickSeenMs;  float pendRefYaw, pendRefPitch;  int pendBuckets;
  int           failedChunks;
  bool          proven;
  int           flatStreak;
  unsigned long yawSuppressUntilMs;
} orb;

struct TrippyObs {
  bool          active;
  int           dir;
  unsigned long lastGoodMs;
  unsigned long chunkStartMs;
  float         acc;
  float         totalDeg;
  bool          showing;
  int           lastShownDeg;
  unsigned long lastShowMs;
  float         prevYaw;
  bool          havePrev;
  float         wrongDirMs;
  unsigned long yawSuppressUntilMs;
} trippy;

struct TornadoObs {
  bool          active;
  int           dir;
  unsigned long startMs;
  unsigned long lastGoodMs;
  float         rollAcc;
  int           revCount;
  bool          showing;
  float         prevR[3][3];
  bool          havePrev;
  float         wrongDirMs;
  unsigned long divingSinceMs;
} tornado;

bool vannyPending();
void vannyHoldRoll(TrickType t, unsigned long nowMs);
void updateBasicTricks(unsigned long nowMs, float dt) {
  if (nowMs - trick.lastCompletedMs < COOLDOWN_MS) {
    if (trick.active) resetTrick();
    return;
  }

  TrickType cType = TRICK_NONE;  int cCat = CAT_NONE;  float cRate = 0;
  bool haveCand = detectEntry(cType, cCat, cRate);

  bool tornadoSuppressing = tornado.showing || (tornado.active && (nowMs - tornado.startMs) >= TORNADO_SUPPRESS_MS) ||
                            (tornadoEndedMs != 0 && (nowMs - tornadoEndedMs) < TORNADO_AFTER_MS);
  bool suppressYawArm  = (cCat == CAT_YAW) &&
                         ((orb.active && orb.showing) || (nowMs < orb.yawSuppressUntilMs) ||
                          (trippy.active && trippy.showing) || (nowMs < trippy.yawSuppressUntilMs) ||
                          tornadoSuppressing);
  bool suppressRollArm = (cCat == CAT_ROLL) && tornadoSuppressing;
  bool suppressArm = suppressYawArm || suppressRollArm;

  if (!trick.active) {
    if (haveCand && !suppressArm) {
      plCandActive = false;
      armTrick(cType, cCat, cRate, nowMs);
      return;
    }
    float aR = fabs(s_roll), aP = fabs(s_pitch), aY = fabs(s_yaw);
    bool plZone = aP > POWERLOOP_ENTRY_RATE && aP < FLIP_ENTRY_RATE &&
                  aP > aR * AXIS_DOMINANCE && aP > aY * AXIS_DOMINANCE;
    if (plZone) {
      if (!plCandActive) { plCandActive = true; plCandStartMs = nowMs; }
      else if (nowMs - plCandStartMs >= POWERLOOP_ARM_MS) {
        plCandActive = false;
        armTrick((s_pitch < 0) ? TRICK_BACKFLIP : TRICK_FRONTFLIP, CAT_FLIP, aP, nowMs);
      }
    } else {
      plCandActive = false;
    }
    return;
  }

  if (haveCand && cCat != (int)trick.category && !suppressArm) {
    armTrick(cType, cCat, cRate, nowMs);
    return;
  }

  unsigned long elapsed = nowMs - trick.startMs;

  if (trick.category == CAT_FLIP) {
    float rate = fabs(s_pitch);
    if (rate > trick.peakRate) trick.peakRate = rate;

    if (rate >= FLIP_SUSTAIN_RATE) {
      trick.flipInDrop = false;
      trick.flipSustainedMs += dt * 1000.0f;
    } else if (!trick.flipInDrop) {
      trick.flipInDrop      = true;
      trick.flipDropStartMs = nowMs;
    }

    trick.accumulated += rate * dt;
    if (s_pitch < 0) trick.flipDegNeg += rate * dt; else trick.flipDegPos += rate * dt;
    {
      float upz = cosf(roll * 0.01745329252f) * cosf(pitch * 0.01745329252f);
      if (upz < trick.flipMinUpZ) trick.flipMinUpZ = upz;
    }

    if (rcSeq != trick.rcSeqSeen) {
      trick.rcSeqSeen = rcSeq;
      trick.thrSum   += throttle;
      trick.thrN++;
      if (trick.accumulated < MATTY_HALF_DEG) { trick.thrSumFirst  += throttle; trick.thrNFirst++;  }
      else                                    { trick.thrSumSecond += throttle; trick.thrNSecond++; }
      if (trick.thrN == 1) { trick.thrPeak = throttle; trick.thrDipMin = throttle; trick.thrRebound = 0; }
      else {
        if (throttle > trick.thrPeak) trick.thrPeak = throttle;
        if (throttle < trick.thrDipMin) trick.thrDipMin = throttle;
        if (trick.accumulated >= MATTY_HALF_DEG && throttle - trick.thrDipMin > trick.thrRebound)
          trick.thrRebound = throttle - trick.thrDipMin;
      }
    }

    bool dirOk = (trick.flipDegNeg > trick.flipDegPos ? trick.flipDegNeg : trick.flipDegPos)
                 >= FLIP_DIR_DOMINANCE * trick.accumulated;
    bool invOk = (trick.flipMinUpZ <= FLIP_INVERT_UPZ);
    bool complete = dirOk && invOk && ((trick.accumulated >= FLIP_MIN_DEG) ||
                    (trick.flipSustainedMs >= FLIP_COMPLETE_MS &&
                     trick.accumulated     >= FLIP_FALLBACK_DEG));

    bool fail = false;
    const char* reason = "";
    if (elapsed > TRICK_TIMEOUT_MS) {
      fail = true; reason = "timeout";
    } else if (trick.flipInDrop && elapsed > 200 &&
               (nowMs - trick.flipDropStartMs) > FLIP_DROP_MS) {
      fail = true; reason = "stalled";
    }

    if (complete) {
      bool trueBackflip = trick.flipDegNeg >= trick.flipDegPos;
      TrickType trueType = trueBackflip ? TRICK_BACKFLIP : TRICK_FRONTFLIP;

      TrickType shown   = trueType;
      float     thrAvg  = (trick.thrN > 0) ? trick.thrSum / trick.thrN : 0.0f;
      float     avgRate = (elapsed > 0) ? trick.accumulated * 1000.0f / (float)elapsed : 0.0f;
      float     base = 0, prePeak = 0;
      bool      haveCtx = thrContext(trick.startMs, base, prePeak);
      float     rise  = (haveCtx && trick.thrN > 0) ? thrAvg - base : 0.0f;
      bool      slow  = (avgRate <= POWERLOOP_MAX_RATE);
      bool      ruleA = trick.thrN >= POWERLOOP_MIN_RC && thrAvg >= POWERLOOP_THROTTLE && slow;
      bool      ruleB = trick.thrN >= POWERLOOP_MIN_RC && haveCtx && rise >= POWERLOOP_RISE && slow;
      bool      plRule = ruleA || ruleB;
      bool      ruleD  = (trueType == TRICK_BACKFLIP) && trick.thrN >= POWERLOOP_MIN_RC &&
                         thrAvg >= POWERLOOP_SLOW_THR && avgRate <= POWERLOOP_SLOW_RATE;
      float     thrFirstAvg  = (trick.thrNFirst  > 0) ? trick.thrSumFirst  / trick.thrNFirst  : 0.0f;
      float     thrSecondAvg = (trick.thrNSecond > 0) ? trick.thrSumSecond / trick.thrNSecond : 0.0f;
      bool      ruleC = (trueType == TRICK_FRONTFLIP) && trick.thrNFirst >= 1 && trick.thrNSecond >= 1 &&
                        (thrSecondAvg - thrFirstAvg) >= MATTY_CATCH_RISE && slow;
      bool      ruleE = (trueType == TRICK_FRONTFLIP) && trick.thrN >= 4 && trick.thrDipMin <= MATTY_CUT_MAX &&
                        trick.thrRebound >= MATTY_REBOUND && slow;
      if      (trueType == TRICK_BACKFLIP  && (plRule || ruleD)) shown = TRICK_POWER_LOOP;
      else if (trueType == TRICK_FRONTFLIP && (plRule || ruleC || ruleE)) shown = TRICK_MATTY_FLIP;

      basicCompletedStartMs = trick.startMs;
      basicCompletedMs = nowMs;
      trick.lastCompletedMs = nowMs;  lastMsType = shown;
      osdTrickCount++;
      osdShow(shown);
      ledLanded();
      printComplete(shown, elapsed, trick.accumulated, trick.peakRate);
      if (trueType == TRICK_BACKFLIP || trueType == TRICK_FRONTFLIP) {
        LogBuf lb;
        lb.print(F("  flip avg thr ")); lb.print(thrAvg, 0);
        lb.print(F(" over ")); lb.print(trick.thrN);
        lb.print(F(" RC samples, avg rate ")); lb.print(avgRate, 0);
        lb.print(F(" deg/s | base ")); lb.print(haveCtx ? base : 0.0f, 0);
        lb.print(F(" rise ")); lb.print(rise, 0);
        lb.print(F(" | 1st/2nd half thr ")); lb.print(thrFirstAvg, 0); lb.print(F("/")); lb.print(thrSecondAvg, 0);
        lb.print(F(" | peak/cut/catch ")); lb.print(trick.thrPeak, 0); lb.print(F("/")); lb.print(trick.thrDipMin, 0); lb.print(F("/")); lb.print(trick.thrRebound, 0);
        lb.print(F(" | rules A/B/C ")); lb.print(ruleA ? 1 : 0); lb.print(ruleB ? 1 : 0); lb.print(ruleC ? 1 : 0);
        if (ruleD) lb.print(F(" +D(slow loop)"));
        lb.println();
        lb.out();
      }
      resetTrick();
      return;
    }
    if (fail) {
      ledFailed();
      printFail(trick.type, reason, trick.accumulated, trick.peakRate);
      resetTrick();
    }
    return;
  }

  float currentAngle = (trick.category == CAT_ROLL) ? roll  : yaw;
  float primaryRate  = (trick.category == CAT_ROLL) ? s_roll : s_yaw;
  float minDeg       = (trick.category == CAT_ROLL) ? ROLL_MIN_DEG   : YAW_MIN_DEG;
  float maxDeg       = (trick.category == CAT_ROLL) ? ROLL_MAX_DEG   : YAW_MAX_DEG;
  float entryRate    = (trick.category == CAT_ROLL) ? ROLL_ENTRY_RATE : YAW_ENTRY_RATE;
  float primAbs      = fabs(primaryRate);

  float dA = angleDelta(currentAngle, trick.lastAngle);
  if (fabs(dA) > 90.0f) dA = 0;  // >90 deg in one sample is not physical: a pole fold
  trick.accumulated += fabs(dA);
  trick.netAngle    += dA;
  trick.lastAngle    = currentAngle;
  if (primAbs > trick.peakRate) trick.peakRate = primAbs;
  if (trick.category == CAT_YAW) {
    if (primAbs >= YAW_FAST_RATE) trick.yawFastMs += dt * 1000.0f;
    trick.totSamples++;
    if (fabs(roll) > 110.0f && fabs(pitch) < 60.0f) trick.invSamples++;
  }

  if      (primaryRate >  30) trick.posSamples++;
  else if (primaryRate < -30) trick.negSamples++;

  if (primAbs < entryRate * 0.35f) {
    if (!trick.lowActive) { trick.lowActive = true; trick.lowSinceMs = nowMs; }
  } else {
    trick.lowActive = false;
  }

  bool fail = false;
  const char* reason = "";
  if (elapsed > TRICK_TIMEOUT_MS) { fail = true; reason = "timeout"; }
  if (!fail && trick.accumulated > maxDeg) { fail = true; reason = "over-rotation"; }
  if (!fail && trick.lowActive && trick.accumulated < minDeg &&
      (nowMs - trick.lowSinceMs) > STALL_MS) { fail = true; reason = "stalled"; }
  if (!fail) {
    int tot = trick.posSamples + trick.negSamples;
    if (tot > 20) {
      float cons = (float)max(trick.posSamples, trick.negSamples) / tot;
      if (cons < DIR_CONSISTENCY) { fail = true; reason = "direction reversal"; }
    }
  }
  if (!fail && trick.accumulated >= 200.0f && fabs(trick.netAngle) < NET_MIN_FRAC * trick.accumulated) {  // judged by angle: half out and half back is no roll
    fail = true;  reason = "direction reversal (out and back)";
  }

  bool complete = (!fail && trick.accumulated >= minDeg && primAbs < entryRate * 0.5f);
  if (complete && trick.category == CAT_YAW) {  // a look-around turn, however fast, is not a spin
    float meanYawRate = (elapsed > 0) ? trick.accumulated * 1000.0f / (float)elapsed : 0.0f;
    if (elapsed > YAW_MAX_MS || trick.peakRate < YAW_MIN_PEAK || meanYawRate < YAW_MIN_MEAN) {
      complete = false;  fail = true;  reason = "too slow - a turn, not a spin";
    } else if (trick.yawFastMs < YAW_FAST_FRAC * (float)elapsed) {
      complete = false;  fail = true;  reason = "wandering - not a snap";
    }
    if (fail) {  // say which limit it missed, for tuning from a real flight
      static char whyBuf[96];
      snprintf(whyBuf, sizeof(whyBuf), "%s; %lu ms, mean %d deg/s, %d%% of it fast", reason, elapsed, (int)meanYawRate,
               elapsed ? (int)(100.0f * trick.yawFastMs / (float)elapsed) : 0);
      reason = whyBuf;
    }
  }

  if (complete) {
    TrickType shown = trick.type;
    if (trick.category == CAT_YAW && trick.totSamples >= 5 &&
        (float)trick.invSamples >= INVYAW_MIN_FRAC * (float)trick.totSamples) {
      shown = (trick.type == TRICK_YAW_RIGHT) ? TRICK_INV_SPIN_RIGHT : TRICK_INV_SPIN_LEFT;
    }
    basicCompletedStartMs = trick.startMs;
    basicCompletedMs = nowMs;
    trick.lastCompletedMs = nowMs;  lastMsType = shown;
    osdTrickCount++;
    if (trick.category == CAT_ROLL && vannyPending()) vannyHoldRoll(shown, nowMs);  // the vanny's own name follows: no ROLL flash first
    else if (!(trick.category == CAT_ROLL && rollRunPending)) osdShow(shown);  // the last roll of a continuous run is not shown on its own
    ledLanded();
    printComplete(shown, elapsed, trick.accumulated, trick.peakRate);
    resetTrick();
    return;
  }
  if (fail) {
    ledFailed();
    printFail(trick.type, reason, trick.accumulated, trick.peakRate);
    resetTrick();
  }
}

unsigned long juicyFlickCompletedMs = 0;

// ---- HALF-LOOP TRICKS - SPLIT-S, IMMELMANN and JUICY FLICK ----
struct HalfLoopObs {
  bool          open;
  bool          dead;
  unsigned long openMs;
  float         quietMs, nonQuietMs, prevQuietMs;
  float         stillMs;
  float         lastQuietYaw;
  float         startYaw;
  float         accR, accP, sgnP;
  float         t90R, t90P;
  bool          has90R, has90P;
  float         peak;
  float         peakP;
  bool          sawInv;
  bool          havePrev;
  float         prevR[3][3];
} hl;
RateSmooth hlSmP, hlSmQ, hlSmR;

void hlReset() {
  hl.open = false;  hl.dead = false;  hl.openMs = 0;
  hl.quietMs = hl.nonQuietMs = hl.prevQuietMs = 0;  hl.stillMs = 0;
  hl.lastQuietYaw = hl.startYaw = 0;
  hl.accR = hl.accP = hl.sgnP = 0;
  hl.t90R = hl.t90P = 0;  hl.has90R = hl.has90P = false;
  hl.peak = 0;  hl.peakP = 0;  hl.sawInv = false;
  hl.havePrev = false;
  hlSmP.reset(); hlSmQ.reset(); hlSmR.reset();
}

static void hlMatrix(float rollDeg, float pitchDeg, float yawDeg, float R[3][3]) {
  const float D2R = 0.01745329252f;
  float phi = rollDeg * D2R;
  float th  = -pitchDeg * D2R;  // BF pitch is nose-DOWN positive
  float psi = (float)HL_YAW_SIGN * yawDeg * D2R;
  float cp = cosf(phi), sp = sinf(phi), ct = cosf(th), st = sinf(th), cy = cosf(psi), sy = sinf(psi);
  R[0][0] = cy*ct;  R[0][1] = cy*st*sp - sy*cp;  R[0][2] = cy*st*cp + sy*sp;
  R[1][0] = sy*ct;  R[1][1] = sy*st*sp + cy*cp;  R[1][2] = sy*st*cp - cy*sp;
  R[2][0] = -st;    R[2][1] = ct*sp;             R[2][2] = ct*cp;
}

static bool hlBodyStep(float R[3][3], float prevR[3][3], bool &havePrev, float &bp, float &bq, float &br) {
  bool ok = havePrev;
  if (ok) {
    float D[3][3];  // D = prevR^T * R
    for (int i = 0; i < 3; i++)
      for (int j = 0; j < 3; j++)
        D[i][j] = prevR[0][i]*R[0][j] + prevR[1][i]*R[1][j] + prevR[2][i]*R[2][j];
    float wx = 0.5f * (D[2][1] - D[1][2]);
    float wy = 0.5f * (D[0][2] - D[2][0]);
    float wz = 0.5f * (D[1][0] - D[0][1]);
    float s  = sqrtf(wx*wx + wy*wy + wz*wz);
    float c  = 0.5f * (D[0][0] + D[1][1] + D[2][2] - 1.0f);
    float k  = (s > 1e-6f) ? (atan2f(s, c) / s) : 1.0f;
    const float R2D = 57.29577951f;
    bp = wx * k * R2D;  bq = wy * k * R2D;  br = wz * k * R2D;
  }
  for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) prevR[i][j] = R[i][j];
  havePrev = true;
  return ok;
}

static void hlClose(const char* why) {
  float lo = (hl.accR < hl.accP) ? hl.accR : hl.accP;
  float hi = (hl.accR < hl.accP) ? hl.accP : hl.accR;
  if (why && hi >= 100.0f && lo >= 60.0f) {
    LogBuf lb;
    lb.print(F("[HL] near-miss: ")); lb.print(why);
    lb.print(F("  roll ")); lb.print(hl.accR, 0);
    lb.print(F(" pitch ")); lb.print(hl.accP, 0);
    lb.print(F(" up% ")); lb.print(hl.accP > 1 ? 100.0f * hl.sgnP / hl.accP : 0.0f, 0);
    lb.print(F(" inv ")); lb.print(hl.sawInv ? 1 : 0);
    lb.print(F(" dyaw ")); lb.print(fabs(angleDelta(yaw, hl.startYaw)), 0);
    lb.print(F(" t90 R/P ")); lb.print(hl.t90R, 0); lb.print(F("/")); lb.print(hl.t90P, 0);
    lb.println(F(" ms"));
    lb.out();
  }
  float q = hl.quietMs, ly = hl.lastQuietYaw;
  bool  hp = hl.havePrev;
  float pr[3][3];
  for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) pr[i][j] = hl.prevR[i][j];
  hlReset();
  hl.quietMs = q;  hl.lastQuietYaw = ly;
  hl.havePrev = hp;
  for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) hl.prevR[i][j] = pr[i][j];
}

void hlUpdate(unsigned long nowMs, float dt) {
  float aR = fabs(s_roll), aP = fabs(s_pitch), aY = fabs(s_yaw);
  float dtMs = dt * 1000.0f;
  bool  quiet    = (aR < HL_QUIET_RATE) && (aP < HL_QUIET_RATE) && (aY < HL_QUIET_RATE);
  bool  upLevel  = (fabs(roll) < HL_UPRIGHT_ROLL) && (fabs(pitch) < HL_LEVEL_PITCH);
  bool  invLevel = (fabs(roll) > HL_INVERT_ROLL)  && (fabs(pitch) < HL_LEVEL_PITCH);

  float R[3][3], bp = 0, bq = 0, br = 0;
  hlMatrix(roll, pitch, yaw, R);
  hlBodyStep(R, hl.prevR, hl.havePrev, bp, bq, br);
  bool still = false;
  {
    float wp = hlSmP.push(bp, dt), wq = hlSmQ.push(bq, dt), wr = hlSmR.push(br, dt);
    float gate = hl.open ? HL_MIN_STEP_RATE_OPEN : HL_MIN_STEP_RATE;
    if (sqrtf(wp*wp + wq*wq + wr*wr) < gate) { bp = 0; bq = 0; br = 0; still = true; }
  }

  if (quiet) {
    hl.quietMs += dtMs;
    if (hl.quietMs >= HL_ARM_QUIET_MS) hl.nonQuietMs = 0;
    else                               hl.nonQuietMs += dtMs;
    if (upLevel) hl.lastQuietYaw = yaw;
  } else {
    if (hl.quietMs >= HL_ARM_QUIET_MS) hl.prevQuietMs = hl.quietMs;
    hl.quietMs = 0;
    hl.nonQuietMs += dtMs;
  }

  if (!hl.open) {
    if (upLevel && !quiet &&
        hl.prevQuietMs >= HL_ARM_QUIET_MS && hl.nonQuietMs <= HL_ARM_WINDOW_MS &&
        (aR > HL_START_RATE || aP > HL_START_RATE)) {
      hl.open      = true;
      hl.openMs    = nowMs;
      hl.startYaw  = hl.lastQuietYaw;
      hl.prevQuietMs = 0;
    } else {
      return;
    }
  }

  float el = (float)(nowMs - hl.openMs);
  hl.stillMs = still ? hl.stillMs + dtMs : 0.0f;
  float gapMs = upLevel ? hl.quietMs : hl.stillMs;
  hl.accR += fabs(bp);
  hl.accP += fabs(bq);
  hl.sgnP += bq;
  if (!hl.has90R && hl.accR >= 90.0f) { hl.has90R = true; hl.t90R = el; }
  if (!hl.has90P && hl.accP >= 90.0f) { hl.has90P = true; hl.t90P = el; }
  if (invLevel) hl.sawInv = true;
  {
    float rr = (dt > 0.0f) ? fabs(bp) / dt : 0.0f, rp = (dt > 0.0f) ? fabs(bq) / dt : 0.0f;
    if (rr > hl.peak) hl.peak = rr;
    if (rp > hl.peak) hl.peak = rp;
    if (rp > hl.peakP) hl.peakP = rp;
  }
  if (hl.accR > HL_HALF_MAX_DEG || hl.accP > HL_HALF_MAX_DEG) hl.dead = true;

  unsigned long hlGapLimit = (hl.has90P && !hl.has90R) ? HL_GAP_MS_IMMELMANN : HL_GAP_MS;

  if (hl.dead) {
    bool deadOver = upLevel && hl.quietMs >= HL_DEAD_SETTLE_MS;
    if (deadOver || hl.quietMs >= hlGapLimit || el > HL_MAX_MS) hlClose(0);
    return;
  }

  float pitchHalfMin = (hl.accP > 1.0f && hl.sgnP <= -HL_DIR_FRAC * hl.accP)
                            ? HL_HALF_MIN_DEG_JUICY : HL_HALF_MIN_DEG;
  if (hl.sawInv && pitchHalfMin > HL_STRONG_FLOOR && fabs(angleDelta(yaw, hl.startYaw)) >= HL_STRONG_DYAW)
    pitchHalfMin = HL_STRONG_FLOOR;
  if (hl.accR >= HL_HALF_MIN_DEG && hl.accP >= pitchHalfMin &&
      upLevel && hl.quietMs >= HL_SETTLE_MS) {
    const char* bad = 0;
    float dyaw = fabs(angleDelta(yaw, hl.startYaw));
    bool  rollFirst  = (hl.t90R + HL_ORDER_MARGIN_MS < hl.t90P);
    bool  pitchFirst = (hl.t90P + HL_ORDER_MARGIN_MS < hl.t90R);
    bool  noseUp     = (hl.sgnP >=  HL_DIR_FRAC * hl.accP);
    bool  noseDown   = (hl.sgnP <= -HL_DIR_FRAC * hl.accP);
    if      (!hl.sawInv)                                   bad = "never inverted";
    else if (!noseUp && !noseDown)                         bad = "pitch not one-sided";
    else if (dyaw < ((noseDown && pitchFirst) ? HL_JUICY_MIN_DYAW : 180.0f - HL_YAW_TOL_DEG)) bad = "heading not reversed";
    else if (!rollFirst && !pitchFirst)                    bad = "halves simultaneous";
    else if (noseDown && rollFirst)                        bad = "nose-down roll-first unclaimed";
    else if (noseDown && pitchFirst && hl.t90P > HL_JUICY_MAX_T90P)
                                                           bad = "pitch half too slow for a JUICY FLICK (needs a snap)";

    if (!bad) {
      TrickType t = pitchFirst ? (noseDown ? TRICK_JUICY_FLICK : TRICK_IMMELMANN) : TRICK_SPLIT_S;
      retractLastCompletion(hl.openMs);
      announceTrick(t, hl.openMs, nowMs, hl.accR + hl.accP, hl.peak);
      if (t == TRICK_JUICY_FLICK) juicyFlickCompletedMs = nowMs;
      { LogBuf lb;  lb.print(F("[HL] timing: window ")); lb.print(el, 0); lb.print(F(" ms, pitch passed 90 deg at ")); lb.print(hl.t90P, 0);
        lb.print(F(" ms, roll at ")); lb.print(hl.t90R, 0);
        lb.print(F(" ms; pitch ")); lb.print(hl.accP, 0); lb.print(F(" roll ")); lb.print(hl.accR, 0);
        lb.print(F(" deg; peak ")); lb.print(hl.peak, 0); lb.print(F(" pitch peak ")); lb.print(hl.peakP, 0); lb.println(F(" deg/s"));  lb.out(); }
      hlClose(0);
      return;
    }
    hlClose(bad);
    return;
  }

  if (!hl.sawInv && upLevel && hl.quietMs >= HL_DUD_SETTLE_MS) { hlClose(0); return; }
  if (gapMs >= hlGapLimit)      { hlClose("gap");     return; }
  if (el > HL_MAX_MS)           { hlClose("timeout"); return; }
}

// ---- FLOP FLIP (pitch) / FLIP FLOP (roll) ----
const float         FF_ENTRY_RATE    =  140.0f;
const float         FF_HALF_MIN_DEG  =  125.0f;
const float         FLIPFLOP_HALF_MIN_DEG =  125.0f;
const float         FLIPFLOP_HALF_MAX_DEG =  245.0f;
const float         FF_MIN_STEP_RATE =   40.0f;
const unsigned long FF_GAP_MS        =    650;
const unsigned long FF_MAX_MS        =   3500;
const float         FLIPFLOP_INVERT_UPZ  = -0.7f;
const float         FLIPFLOP_INVERT_ROLL = 160.0f;

struct FlipFlopObs {
  bool          active;
  unsigned long openMs, lastGoodMs;
  int           dir;
  float         phaseAcc;
  bool          havePhase1;
  float         phase1Deg;
  float         peak;
  bool          curInvert;
  bool          phase1Invert;
  bool          startUp;
};
FlipFlopObs flopFlip;
FlipFlopObs flipFlop;
bool         ffHavePrevR;
float        ffPrevR[3][3];
RateSmooth   ffSmP, ffSmQ;

void ffReset(FlipFlopObs &o);
void ffReset(FlipFlopObs &o) {
  o.active = false;  o.openMs = 0;  o.lastGoodMs = 0;
  o.dir = 0;  o.phaseAcc = 0;  o.havePhase1 = false;  o.phase1Deg = 0;  o.peak = 0;
  o.curInvert = false;  o.phase1Invert = false;  o.startUp = false;
}

void ffUpdate(FlipFlopObs &o, float rate, float dt, unsigned long nowMs, TrickType tt, float entryRate, float halfMinDeg, float halfMaxDeg, bool requireInvert);
void ffUpdate(FlipFlopObs &o, float rate, float dt, unsigned long nowMs, TrickType tt, float entryRate, float halfMinDeg, float halfMaxDeg, bool requireInvert) {
  float aRate = fabs(rate);
  float upzNow = cosf(roll * 0.01745329252f) * cosf(pitch * 0.01745329252f);
  bool  invertedNow = requireInvert && (fabs(roll) >= FLIPFLOP_INVERT_ROLL) && (upzNow <= FLIPFLOP_INVERT_UPZ);

  if (!o.active) {
    if (aRate >= entryRate) {
      o.active = true;  o.openMs = nowMs;  o.lastGoodMs = nowMs;
      o.dir = (rate >= 0) ? 1 : -1;
      o.phaseAcc = aRate * dt;  o.havePhase1 = false;  o.phase1Deg = 0;  o.peak = aRate;
      o.curInvert = invertedNow;  o.phase1Invert = false;  o.startUp = (upzNow > 0.0f);
    }
    return;
  }

  if (aRate > o.peak) o.peak = aRate;
  bool moving = aRate > 0.0f;
  if (moving) o.lastGoodMs = nowMs;
  int sgn = (rate > 0.0f) ? 1 : (rate < 0.0f ? -1 : 0);
  if (invertedNow) o.curInvert = true;

  if (moving && sgn != o.dir) {
    if (!o.havePhase1) {
      if (o.phaseAcc >= halfMinDeg && o.phaseAcc <= halfMaxDeg) {
        o.havePhase1 = true;  o.phase1Deg = o.phaseAcc;  o.phase1Invert = o.curInvert;
      }
      o.dir = sgn;  o.phaseAcc = aRate * dt;  o.curInvert = invertedNow;
    } else {
      unsigned long keepGood = nowMs;
      ffReset(o);
      o.active = true;  o.openMs = nowMs;  o.lastGoodMs = keepGood;
      o.dir = sgn;  o.phaseAcc = aRate * dt;  o.peak = aRate;  o.curInvert = invertedNow;  o.startUp = (upzNow > 0.0f);
      return;
    }
  } else {
    o.phaseAcc += aRate * dt;
  }

  if (o.havePhase1 && o.phaseAcc >= halfMinDeg && (!requireInvert || (o.startUp && o.phase1Invert && o.curInvert))) {
    retractLastCompletion(o.openMs);
    announceTrick(tt, o.openMs, nowMs, o.phase1Deg + o.phaseAcc, o.peak);
    ffReset(o);
    return;
  }

  if ((nowMs - o.lastGoodMs) >= FF_GAP_MS) { ffReset(o); return; }
  if ((nowMs - o.openMs)      > FF_MAX_MS) { ffReset(o); return; }
}

void flipFlopsUpdate(unsigned long nowMs, float dt) {
  float R[3][3], bp = 0, bq = 0, br = 0;
  hlMatrix(roll, pitch, yaw, R);
  bool ok = hlBodyStep(R, ffPrevR, ffHavePrevR, bp, bq, br);
  if (!ok) return;

  float wp = ffSmP.push(bp, dt), wq = ffSmQ.push(bq, dt);
  if (fabs(wp) < FF_MIN_STEP_RATE) wp = 0.0f;
  if (fabs(wq) < FF_MIN_STEP_RATE) wq = 0.0f;

  ffUpdate(flopFlip, wq, dt, nowMs, TRICK_FLOP_FLIP, FF_ENTRY_RATE, FLIPFLOP_HALF_MIN_DEG, FLIPFLOP_HALF_MAX_DEG, true);
  ffUpdate(flipFlop, wp, dt, nowMs, TRICK_FLIP_FLOP, FF_ENTRY_RATE, FLIPFLOP_HALF_MIN_DEG, FLIPFLOP_HALF_MAX_DEG, true);
}

// ---- LOOKBACK - yaw half-spin one way, then the opposite way, back to heading ----
const float LOOKBACK_ENTRY_RATE = YAW_ENTRY_RATE;
const float LOOKBACK_HALF_MAX_DEG = 225.0f;
FlipFlopObs lookback;

bool fig8Busy();
void lookbackUpdate(unsigned long nowMs, float dt) {
  if (fig8Busy()) { ffReset(lookback); return; }
  float wy = s_yaw;
  if (fabs(wy) < FF_MIN_STEP_RATE) wy = 0.0f;
  ffUpdate(lookback, wy, dt, nowMs, TRICK_LOOKBACK, LOOKBACK_ENTRY_RATE, FF_HALF_MIN_DEG, LOOKBACK_HALF_MAX_DEG, false);
}

// ---- CARTWHEEL - a yaw spin held in the KNIFE EDGE bank position ----
const float         CW_ENTRY_RATE    = YAW_ENTRY_RATE;
const float         CW_MIN_DEG       = YAW_MIN_DEG;
const float         CW_MIN_STEP_RATE =   40.0f;
const unsigned long CW_GAP_MS        =    650;
const unsigned long CW_WRONG_DIR_MS  =    200;
const float         CW_STANCE_YAW    =   60.0f;
const float         CW_STANCE_PITCH  =   45.0f;
const unsigned long CW_STANCE_MS     =   5000;

struct CartwheelObs {
  bool          active;
  int           bankDir;
  int           yawDir;
  float         acc;
  unsigned long openMs, lastGoodMs;
  float         peak;
  float         wrongDirMs;
  float         netYaw;
} cartwheel;
bool       cwHavePrevR;
float      cwPrevR[3][3];
RateSmooth cwSmR;
int           cwStanceSide = 0;
unsigned long cwStanceMs   = 0;
int           cwBankLatch  = 0;
bool          cwWasBanked  = false;

void cartwheelReset() {
  cartwheel.active = false;  cartwheel.bankDir = 0;  cartwheel.yawDir = 0;
  cartwheel.acc = 0;  cartwheel.openMs = 0;  cartwheel.lastGoodMs = 0;
  cartwheel.peak = 0;  cartwheel.wrongDirMs = 0;
  cartwheel.netYaw = 0;
}

static TrickType cartwheelTrickType() {
  int yawd = (fabs(cartwheel.netYaw) > 1.0f) ? ((cartwheel.netYaw > 0) ? 1 : -1) : cartwheel.yawDir;
  return (cartwheel.bankDir == yawd) ? TRICK_CARTWHEEL : TRICK_CARTWHEEL_SWITCH;
}

void cartwheelUpdate(unsigned long nowMs, float dt) {
  float R[3][3], bp = 0, bq = 0, br = 0;
  hlMatrix(roll, pitch, yaw, R);
  bool ok = hlBodyStep(R, cwPrevR, cwHavePrevR, bp, bq, br);
  if (!ok) return;

  float wr = cwSmR.push(br, dt);
  if (fabs(wr) < CW_MIN_STEP_RATE) wr = 0.0f;
  float aYaw = fabs(wr);

  bool bankedNow = fabs(roll) >= KNIFE_ROLL_MIN;
  if (bankedNow && !cwWasBanked) cwBankLatch = (roll >= 0) ? 1 : -1;
  cwWasBanked = bankedNow;

// In a cartwheel the craft turns about a horizontal axis, so the Euler roll flips between +90 and -90 each time the nose passes vertical:
// the bank side cannot be read off the roll at whatever moment the spin is first noticed (a lazy spin is noticed late, maybe on the far half).
// The side is taken from the calm knife-edge hold before the spin instead.
  if (fabs(roll) >= KNIFE_ROLL_MIN && fabs(roll) <= KNIFE_ROLL_MAX && fabs(pitch) < CW_STANCE_PITCH && fabs(wr) < CW_STANCE_YAW && !cartwheel.active) {
    cwStanceSide = (roll >= 0) ? 1 : -1;  cwStanceMs = nowMs;
  }

  if (!cartwheel.active) {
    bool bankedKnifeEdge = fabs(roll) >= KNIFE_ROLL_MIN && fabs(roll) <= KNIFE_ROLL_MAX;
    bool levelPitch      = fabs(pitch) < HOLD_LEVEL_PITCH;
    if (bankedKnifeEdge && levelPitch && aYaw >= CW_ENTRY_RATE) {
      cartwheel.active   = true;
      cartwheel.bankDir  = (cwStanceSide != 0 && (nowMs - cwStanceMs) <= CW_STANCE_MS) ? cwStanceSide : ((cwBankLatch != 0) ? cwBankLatch : ((roll >= 0) ? 1 : -1));
      cartwheel.yawDir   = (wr   >= 0) ? 1 : -1;
      cartwheel.acc      = aYaw * dt;
      cartwheel.netYaw   = wr * dt;
      cartwheel.peak     = aYaw;
      cartwheel.openMs = cartwheel.lastGoodMs = nowMs;
      cartwheel.wrongDirMs = 0;
    }
    return;
  }

  if (aYaw > cartwheel.peak) cartwheel.peak = aYaw;
  cartwheel.netYaw += wr * dt;
  int  sgn    = (wr >= 0) ? 1 : -1;
  bool moving = aYaw > 0.0f;
  if (moving) cartwheel.lastGoodMs = nowMs;
  if (moving && sgn == cartwheel.yawDir) {
    cartwheel.wrongDirMs = 0;
    cartwheel.acc += aYaw * dt;
  } else if (moving) {
    cartwheel.wrongDirMs += dt * 1000.0f;
    if (cartwheel.wrongDirMs >= CW_WRONG_DIR_MS) { cartwheelReset(); return; }
  }

  if (cartwheel.acc >= CW_MIN_DEG) {
    TrickType t = cartwheelTrickType();
    retractLastCompletion(cartwheel.openMs);
    announceTrick(t, cartwheel.openMs, nowMs, cartwheel.acc, cartwheel.peak);
    cartwheelReset();
    return;
  }

  if ((nowMs - cartwheel.lastGoodMs) > CW_GAP_MS) { cartwheelReset(); return; }
}

// ---- RUBIKS CUBE - pitch half, full roll, pitch half again (same direction) ----
const float         RC_HALF_MIN_DEG  =  130.0f;
const float         RC_HALF_MAX_DEG  =  230.0f;
const float         RC_ROLL_MIN_DEG  =  300.0f;
const float         RC_ROLL_MAX_DEG  =  430.0f;
const float         RC_ENTRY_RATE    =  140.0f;
const float         RC_MIN_STEP_RATE =   40.0f;
const unsigned long RC_GAP_MS        =    900;
const unsigned long RC_MAX_MS        =   5000;
const unsigned long RC_LINK_MS       =    700;
const unsigned long RC_PHASE3_MS     =    900;

struct RubiksObs {
  bool          active;
  int           phase;
  int           pitchDir;
  float         phaseAcc;
  float         phase1Deg;
  float         rollDeg;
  float         peak;
  unsigned long openMs, lastGoodMs;
  unsigned long inRangeMs;
  unsigned long phase3Ms;
  bool          havePrevR;
  float         prevR[3][3];
} rubiks;
RateSmooth rcSmP, rcSmQ;

void rubiksReset(const char* why) {
  if (why && (rubiks.phase >= 2 || rubiks.phaseAcc >= 60.0f)) {
    LogBuf lb;
    lb.print(F("[RUBIKS] near-miss: ")); lb.print(why);
    lb.print(F("  phase ")); lb.print(rubiks.phase);
    lb.print(F(" acc ")); lb.print(rubiks.phaseAcc, 0);
    lb.print(F(" phase1 ")); lb.print(rubiks.phase1Deg, 0);
    lb.print(F(" roll ")); lb.print(rubiks.rollDeg, 0);
    lb.println();
    lb.out();
  }
  rubiks.active = false;  rubiks.phase = 0;  rubiks.pitchDir = 0;
  rubiks.phaseAcc = 0;  rubiks.phase1Deg = 0;  rubiks.rollDeg = 0;  rubiks.peak = 0;
  rubiks.openMs = 0;  rubiks.lastGoodMs = 0;  rubiks.inRangeMs = 0;  rubiks.phase3Ms = 0;
}

void rubiksUpdate(unsigned long nowMs, float dt) {
  float R[3][3], bp = 0, bq = 0, br = 0;
  hlMatrix(roll, pitch, yaw, R);
  bool ok = hlBodyStep(R, rubiks.prevR, rubiks.havePrevR, bp, bq, br);
  if (!ok) return;

  float wp = rcSmP.push(bp, dt), wq = rcSmQ.push(bq, dt);
  if (fabs(wp) < RC_MIN_STEP_RATE) wp = 0.0f;
  if (fabs(wq) < RC_MIN_STEP_RATE) wq = 0.0f;

  if (!rubiks.active) {
    if (fabs(wq) >= RC_ENTRY_RATE) {
      rubiks.active = true;  rubiks.phase = 1;
      rubiks.openMs = nowMs;  rubiks.lastGoodMs = nowMs;
      rubiks.pitchDir  = (wq >= 0) ? 1 : -1;
      rubiks.phaseAcc  = fabs(wq) * dt;
      rubiks.phase1Deg = 0;  rubiks.rollDeg = 0;  rubiks.peak = fabs(wq);
    }
    return;
  }

  if (fabs(wp) > rubiks.peak) rubiks.peak = fabs(wp);
  if (fabs(wq) > rubiks.peak) rubiks.peak = fabs(wq);
  bool activeAxisMoving = (rubiks.phase == 2) ? (wp != 0.0f) : (wq != 0.0f);
  if (activeAxisMoving) rubiks.lastGoodMs = nowMs;

  bool sameDir      = (wq >= 0) == (rubiks.pitchDir > 0);
  bool transitioned = false;

  if (rubiks.phase == 1 || rubiks.phase == 3) {
    if (sameDir) rubiks.phaseAcc += fabs(wq) * dt;
    bool inRange = rubiks.phaseAcc >= RC_HALF_MIN_DEG && rubiks.phaseAcc <= RC_HALF_MAX_DEG;
    if (!inRange) rubiks.inRangeMs = 0;
    else if (rubiks.inRangeMs == 0) rubiks.inRangeMs = nowMs;

    if (rubiks.phase == 1 && inRange && fabs(wp) >= RC_ENTRY_RATE) {
      if ((nowMs - rubiks.inRangeMs) > RC_LINK_MS) { rubiksReset("slow link pitch->roll"); return; }
      rubiks.phase1Deg = rubiks.phaseAcc;
      rubiks.phase     = 2;
      rubiks.phaseAcc  = fabs(wp) * dt;
      rubiks.inRangeMs = 0;
      transitioned     = true;
    } else if (rubiks.phase == 3 && inRange) {
      if ((nowMs - rubiks.phase3Ms) > RC_PHASE3_MS) { rubiksReset("slow final pitch half"); return; }
      retractLastCompletion(rubiks.openMs);
      announceTrick(TRICK_RUBIKS_CUBE, rubiks.openMs, nowMs,
                    rubiks.phase1Deg + rubiks.rollDeg + rubiks.phaseAcc, rubiks.peak);
      rubiksReset(0);
      return;
    } else if (rubiks.phaseAcc > RC_HALF_MAX_DEG) {
      rubiksReset("pitch overshot half-range");
      return;
    }
  } else {
    rubiks.phaseAcc += fabs(wp) * dt;
    bool inRange = rubiks.phaseAcc >= RC_ROLL_MIN_DEG && rubiks.phaseAcc <= RC_ROLL_MAX_DEG;
    if (!inRange) rubiks.inRangeMs = 0;
    else if (rubiks.inRangeMs == 0) rubiks.inRangeMs = nowMs;

    if (inRange && fabs(wq) >= RC_ENTRY_RATE && sameDir) {
      if ((nowMs - rubiks.inRangeMs) > RC_LINK_MS) { rubiksReset("slow link roll->pitch"); return; }
      rubiks.rollDeg  = rubiks.phaseAcc;
      rubiks.phase    = 3;
      rubiks.phaseAcc = fabs(wq) * dt;
      rubiks.inRangeMs = 0;
      rubiks.phase3Ms = nowMs;
      transitioned    = true;
    } else if (rubiks.phaseAcc > RC_ROLL_MAX_DEG) {
      rubiksReset("roll overshot - more than one revolution");
      return;
    }
  }

  if (!transitioned && (nowMs - rubiks.lastGoodMs) >= RC_GAP_MS) { rubiksReset("gap");     return; }
  if ((nowMs - rubiks.openMs) > RC_MAX_MS)                       { rubiksReset("timeout"); return; }
}

// ---- FLIP / ROLL STREAKS - DOUBLE/TRIPLE/QUAD/PENTA [BACKFLIP/FRONTFLIP/ROLL] ----
const float         STREAK_ENTRY_RATE   =  150.0f;
const float         STREAK_SUSTAIN_RATE =   60.0f;
const unsigned long STREAK_STOP_MS      =    250;
const unsigned long STREAK_WRONG_DIR_MS =    200;
const int           STREAK_MAX_TIER     =      5;

struct StreakObs {
  bool          active;
  int           dir;
  float         acc;
  int           revCount;
  unsigned long lastGoodMs;
  unsigned long startMs;
  unsigned long lastSeenCompletedMs;
  int           ordinaryCompletions;
  float         peak;
  float         wrongDirMs;
  bool          tainted;
};
StreakObs flipStreak;
StreakObs rollStreak;

void streakReset(StreakObs &s);
void streakReset(StreakObs &s) {
  s.active = false;  s.dir = 0;  s.acc = 0;  s.revCount = 0;
  s.lastGoodMs = 0;  s.startMs = 0;  s.ordinaryCompletions = 0;  s.peak = 0;
  s.wrongDirMs = 0;  s.tainted = false;
  s.lastSeenCompletedMs = trick.lastCompletedMs;
}

static const char* streakTierWord(int revCount) {
  int tier = (revCount > STREAK_MAX_TIER) ? STREAK_MAX_TIER : revCount;
  switch (tier) {
    case 2:  return "DOUBLE";
    case 3:  return "TRIPLE";
    case 4:  return "QUAD";
    default: return "PENTA";
  }
}

void streakUpdate(StreakObs &s, float rate, float dt, unsigned long nowMs,
                   const char* nameA, const char* nameB, bool useCorkscrew);
void streakUpdate(StreakObs &s, float rate, float dt, unsigned long nowMs,
                   const char* nameA, const char* nameB, bool useCorkscrew) {
  if (trick.lastCompletedMs != s.lastSeenCompletedMs) {
    s.lastSeenCompletedMs = trick.lastCompletedMs;
    if (s.active) {
      s.ordinaryCompletions++;
      if (lastCompletedType == TRICK_POWER_LOOP || lastCompletedType == TRICK_MATTY_FLIP) s.tainted = true;
    }
  }

  float aRate = fabs(rate);

  if (!s.active) {
    if (aRate >= STREAK_ENTRY_RATE) {
      s.active = true;  s.dir = (rate >= 0) ? 1 : -1;
      s.acc = aRate * dt;  s.revCount = 0;  s.peak = aRate;
      s.lastGoodMs = nowMs;  s.startMs = nowMs;
      s.lastSeenCompletedMs = trick.lastCompletedMs;  s.ordinaryCompletions = 0;
    }
    return;
  }

  if (aRate > s.peak) s.peak = aRate;
  int  sgn    = (rate >= 0) ? 1 : -1;
  bool moving = aRate >= STREAK_SUSTAIN_RATE;
  if (moving) s.lastGoodMs = nowMs;

  if (moving && sgn == s.dir) {
    s.wrongDirMs = 0;
    s.acc += aRate * dt;
    while (s.acc >= 360.0f) { s.acc -= 360.0f; s.revCount++; }
  } else if (moving) {
    s.wrongDirMs += dt * 1000.0f;
  }
  bool reversed = moving && sgn != s.dir && s.wrongDirMs >= STREAK_WRONG_DIR_MS;
  bool stopped  = (nowMs - s.lastGoodMs) >= STREAK_STOP_MS;

  if (stopped || reversed) {
    if (s.acc >= 270.0f) { s.revCount++; s.acc = 0.0f; }

    if (s.revCount >= 2 && !s.tainted) {
      const char* base = (s.dir >= 0) ? nameA : nameB;
      char dispLog[OSD_FIELD_W + 16];
      char dispOsd[OSD_FIELD_W + 8];
      bool isCork = useCorkscrew && s.revCount >= 4;
      if (isCork) {
        snprintf(dispLog, sizeof(dispLog), "CORKSCREW");
        snprintf(dispOsd,  sizeof(dispOsd),  "CORKSCREW");
      } else {
        const char* osdBase = !strcmp(base, "SWITCH ROLL") ? "SW ROLL" : base;
        if (s.revCount > STREAK_MAX_TIER) {
          snprintf(dispLog, sizeof(dispLog), "%s %d", base, s.revCount);
          snprintf(dispOsd, sizeof(dispOsd), "%s %d", osdBase, s.revCount);
        } else {
          snprintf(dispLog, sizeof(dispLog), "%s %s", streakTierWord(s.revCount), base);
          snprintf(dispOsd, sizeof(dispOsd), "%s %s", streakTierWord(s.revCount), osdBase);
        }
      }
      for (int i = 0; i < s.ordinaryCompletions && osdTrickCount > 0; i++) osdTrickCount--;
      resetTrick();
      trick.lastCompletedMs = nowMs;  lastMsType = TRICK_NONE;
      osdTrickCount++;
      if (s.ordinaryCompletions > 0) printStreakTakeback(s.ordinaryCompletions, base);
      osdShowNamed(dispOsd);
      ledLanded();
      printCompleteNamed(dispLog, (unsigned long)(nowMs - s.startMs), s.revCount * 360.0f, s.peak);
      if (isCork) {
        LogBuf lb;
        lb.print(F("[STREAK] corkscrew ")); lb.print(s.revCount); lb.print(F(" ROLLS as ")); lb.println(base);
        lb.out();
      }
    }
    if (reversed) {
      streakReset(s);
      s.active = true;  s.dir = sgn;  s.acc = aRate * dt;  s.peak = aRate;
      s.lastGoodMs = nowMs;  s.startMs = nowMs;
    } else {
      streakReset(s);
    }
  }
}

void streaksUpdate(unsigned long nowMs, float dt) {
  streakUpdate(flipStreak, s_pitch, dt, nowMs, "FRONTFLIP", "BACKFLIP",   false);
  streakUpdate(rollStreak, s_roll,  dt, nowMs, "ROLL",      "SWITCH ROLL", true);
  if (!rollStreak.active) tornadoRunMs = 0; else if (tornado.showing) tornadoRunMs += dt * 1000.0f;
  if (tornadoRunMs >= 700.0f) rollStreak.tainted = true;
  rollRunPending = rollStreak.active && !rollStreak.tainted && (rollStreak.revCount + (rollStreak.acc >= 270.0f ? 1 : 0)) >= 2;
}

// ---- ORBIT - a sustained, held-bank turn flown WITH the throttle up ----

static void orbMeans(float &meanBank, float &consist, float &meanPitch, float &meanThr) {
  meanBank  = (orb.bankT > 0) ? orb.bankAbsT / orb.bankT : 0.0f;
  float side = orb.posT + orb.negT;
  consist   = (side > 0) ? ((orb.posT > orb.negT) ? orb.posT : orb.negT) / side : 0.0f;
  meanPitch = (orb.bankT > 0) ? orb.pitchSumT / orb.bankT : 0.0f;
  meanThr   = (orb.thrT > 0) ? orb.thrSumT / orb.thrT : 0.0f;
}

static void orbBankSpread(float &bankSd, float &peakRatio) {
  float m = (orb.turnT > 0.0f) ? orb.rollSumT / orb.turnT : 0.0f;
  float v = (orb.turnT > 0.0f) ? orb.rollSqT / orb.turnT - m * m : 0.0f;
  bankSd = (v > 0.0f) ? sqrtf(v) : 0.0f;
  float mr = (orb.turnT > 0.0f) ? orb.rateSumT / orb.turnT : 0.0f;
  peakRatio = (mr > 1.0f) ? orb.rateMaxT / mr : 0.0f;
}

static void orbSmooth(unsigned long nowMs, float &straightFrac, float &cv);
static bool orbIsOval(unsigned long nowMs) {
  float sf, cv, bsd, pk;  orbSmooth(nowMs, sf, cv);  orbBankSpread(bsd, pk);
  if (cv > ORB_MAX_RATE_CV) return true;
  return cv >= ORB_SOFT_RATE_CV && (pk >= ORB_OVAL_PEAK_RATIO || bsd >= ORB_OVAL_BANK_SD);
}

static void orbSmooth(unsigned long nowMs, float &straightFrac, float &cv) {
  float wall = (float)(nowMs - orb.lapStartMs) / 1000.0f;
  straightFrac = (wall > 0.5f) ? 1.0f - orb.turnT / wall : 0.0f;
  if (straightFrac < 0.0f) straightFrac = 0.0f;
  float mean = (orb.turnT > 0.0f) ? orb.rateSumT / orb.turnT : 0.0f;
  float var  = (orb.turnT > 0.0f) ? orb.rateSqT / orb.turnT - mean * mean : 0.0f;
  cv = (mean > 1.0f && var > 0.0f) ? sqrtf(var) / mean : 0.0f;
}

static TrickType orbTrickType() { return (orb.dir < 0) ? TRICK_ORBIT : TRICK_ORBIT_SWITCH; }

static void fitLiveText(char* out, size_t n, const char* name, long value) {
  snprintf(out, n, "%s %ld", name, value);
  if (strlen(out) > OSD_FIELD_W && strncmp(name, "SWITCH ", 7) == 0)
    snprintf(out, n, "SW %s %ld", name + 7, value);
}

static void orbShowLive() {
  char disp[OSD_FIELD_W + 6];
  fitLiveText(disp, sizeof(disp), trickName(orbTrickType()), (long)orb.totalDeg);
  osdShowSticky(disp);
}

void orbReset() {
  bool wasShowing = orb.showing;
  int  totalDeg   = (int)orb.totalDeg;
  unsigned long endMs = millis();
  orb.active = false;  orb.dir = 0;  orb.lapStartMs = orb.lastGoodMs = 0;
  orb.acc = 0;  orb.bankAbsT = orb.bankT = orb.posT = orb.negT = 0;
  orb.pitchSumT = 0;
  orb.turnT = orb.rateSumT = orb.rateSqT = 0;  orb.rollSumT = orb.rollSqT = orb.rateMaxT = 0;  orb.unevenLap = false;
  orb.thrSumT = orb.thrT = 0;
  orb.totalDeg = 0;  orb.showing = false;  orb.lastShownDeg = -1;  orb.lastShowMs = 0;
  orb.havePrev = false;
  orb.wrongDirMs = 0;
  orb.flatStreak = 0;  orb.failedChunks = 0;  orb.proven = false;  orb.hotMs = 0;
  orb.pending = false;  orb.pendBuckets = 0;  orb.trickSeenMs = trick.lastCompletedMs;
  orb.pitBSum = orb.yawBSum = 0;  orb.depNow = false;  orb.depMs = 0;  orb.refYaw = 0;  orb.vsMs = 0;
  orb.thrDevMs = orb.thrBucketSum = orb.thrBucketT = 0;  orb.thrHistHead = orb.thrHistCount = 0;  orb.thrDevNow = false;
  if (wasShowing) {
    osdEndSticky();
    orb.yawSuppressUntilMs = endMs + ORBIT_EXIT_COOLDOWN_MS;
    LogBuf lb;
    lb.print(F("  orbit ended: ")); lb.print(totalDeg); lb.print(F(" deg total (~"));
    lb.print((int)(totalDeg / ORB_LAP_DEG)); lb.println(F(" lap(s))"));
    lb.out();
  }
}

static void orbNewLap(unsigned long nowMs) {
  orb.lapStartMs = nowMs;  orb.acc = 0;
  orb.bankAbsT = orb.bankT = orb.posT = orb.negT = 0;
  orb.pitchSumT = 0;
  orb.turnT = orb.rateSumT = orb.rateSqT = 0;  orb.rollSumT = orb.rollSqT = orb.rateMaxT = 0;
  orb.thrSumT = orb.thrT = 0;
}

static void orbNearMiss(const char* why, float meanBank, float consist, float meanPitch, float meanThr) {
  if (fabs(orb.acc) < 40.0f) return;
  LogBuf lb;
  lb.print(F("[ORBIT] near-miss: ")); lb.print(why);
  lb.print(F("  turned ")); lb.print(fabs(orb.acc), 0);
  lb.print(F(" / ")); lb.print(ORB_LAP_DEG, 0); lb.print(F(" deg"));
  if (orb.thrT > 0) { lb.print(F(", thr ")); lb.print(meanThr, 0); }
  { float sf, cv, bsd, pk;  orbSmooth(millis(), sf, cv);  orbBankSpread(bsd, pk);  if (orb.turnT > 1.0f) { lb.print(F(", rate cv ")); lb.print(cv, 2); lb.print(F(", bank sd ")); lb.print(bsd, 1); lb.print(F(", peak/mean ")); lb.print(pk, 2); } }
  if (orb.bankT > 0) {
    lb.print(F(", bank ")); lb.print(meanBank, 0);
    lb.print(F(" deg (same side ")); lb.print(consist * 100.0f, 0); lb.print(F("%)"));
    lb.print(F(", pitch ")); lb.print(meanPitch, 0); lb.print(F(" deg"));
  }
  lb.println();
  lb.out();
}

void orbUpdate(unsigned long nowMs, float dt) {
  float dY = 0;
  bool  haveStep = orb.havePrev;
  if (haveStep) dY = angleDelta(yaw, orb.prevYaw);
  orb.prevYaw = yaw;  orb.havePrev = true;
  if (!haveStep) return;

  float aRate = fabs(s_yaw);
  int   sgn   = (s_yaw > 0) ? 1 : -1;
  if (orb.showing && !orb.pending && trick.lastCompletedMs != orb.trickSeenMs) {
    orb.trickSeenMs = trick.lastCompletedMs;
    if (orb.thrHistCount >= 12) {
      float py = 0, pp = 0;  int n = 0;
      for (int i = 8; i < orb.thrHistCount; i++) {
        int ix = (orb.thrHistHead - 1 - i + ORB_THR_HIST_N) % ORB_THR_HIST_N;
        py += orb.yawHist[ix]; pp += orb.pitHist[ix]; n++;
      }
      orb.pendRefYaw = py / n;  orb.pendRefPitch = pp / n;
      orb.pending = true;  orb.pendStartMs = nowMs;  orb.pendBuckets = 0;
    }
  }
  if (orb.pending && (nowMs - orb.pendStartMs) > ORB_RQ_MS) {
    float mb, cs, mp, mt;  orbMeans(mb, cs, mp, mt);
    orbNearMiss("trick, then not the same circle", mb, cs, mp, mt);
    orbReset();
    orb.yawSuppressUntilMs = 0;
    return;
  }
  float rateCeiling = (orb.active && orb.totalDeg >= ORB_YAW_KILL_DEG) ? ORB_MAX_RATE_SUSTAINED : ORB_MAX_RATE;
  bool  turning = (fabs(pitch) < ORB_MAX_PITCH) && (fabs(roll) < ORB_MAX_ROLL) &&
                  (fabs(s_roll) < ORB_MAX_OTHER) && (fabs(s_pitch) < ORB_MAX_OTHER) &&
                  (aRate >= ORB_MIN_RATE) && (aRate <= rateCeiling) && (fabs(dY) < 30.0f);
  if (orb.showing) turning = turning && (fabs(roll) >= ORB_MIN_BANK_FLOOR) && (pitch >= 0.0f);

  if (orb.thrSlow <= 0.0f) orb.thrSlow = throttle;
  else orb.thrSlow += (throttle - orb.thrSlow) * ((dt / 0.7f) > 1.0f ? 1.0f : (dt / 0.7f));
  if (!orb.active && nowMs < orb.startLockoutMs && fabs(orb.thrSlow - orb.lockoutThrRef) > ORB_THR_DEV) turning = false;

  if (turning && orb.active && sgn != orb.dir) {
    orb.wrongDirMs += dt * 1000.0f;
    if (orb.wrongDirMs < ORB_WRONG_DIR_MS) turning = false;
    else {
      orbReset();
      orb.active = true;  orb.dir = sgn;  orbNewLap(nowMs);
      orb.prevYaw = yaw;  orb.havePrev = true;
    }
  } else {
    orb.wrongDirMs = 0;
  }

  if (orb.showing && aRate > ORB_EXIT_RATE) orb.hotMs += dt * 1000.0f; else orb.hotMs = 0;
  if (orb.showing && orb.hotMs >= ORB_EXIT_MS) {
    orbReset();
    orb.yawSuppressUntilMs = 0;
    return;
  }

  if (!turning) {
    if (!orb.showing && orb.active && (nowMs - orb.lastGoodMs) > 1000) {
      orb.thrHistHead = orb.thrHistCount = 0;  orb.thrBucketSum = orb.thrBucketT = 0;
      orb.thrDevNow = false;  orb.thrDevMs = 0;
    }
    unsigned long gapLimit = orb.showing ? ORB_END_GAP_MS : ORB_GAP_MS;
    if (orb.active && (nowMs - orb.lastGoodMs) > gapLimit) {
      float mb, cs, mp, mt;  orbMeans(mb, cs, mp, mt);
      orbNearMiss("stopped turning", mb, cs, mp, mt);
      orbReset();
    }
    orb.prevYaw = yaw;  orb.havePrev = true;
    return;
  }
  if (!orb.active) { orb.active = true; orb.dir = sgn; orbNewLap(nowMs); }
  orb.lastGoodMs = nowMs;

  if (!orb.showing && trick.lastCompletedMs != 0 && trick.lastCompletedMs >= orb.lapStartMs) {
    orbReset();
    orb.prevYaw = yaw;  orb.havePrev = true;
    return;
  }
  if (!orb.pending) {
    orb.acc      += dY * (float)orb.dir;
    orb.totalDeg += fabs(dY);
  }

  if (!orb.showing && orb.totalDeg >= ORB_YAW_KILL_DEG &&
      trick.active && trick.category == CAT_YAW) resetTrick();
  orb.bankAbsT += fabs(roll) * dt;
  orb.bankT    += dt;
  orb.turnT += dt;  orb.rateSumT += aRate * dt;  orb.rateSqT += aRate * aRate * dt;
  orb.rollSumT += roll * dt;  orb.rollSqT += roll * roll * dt;  if (aRate > orb.rateMaxT) orb.rateMaxT = aRate;
  if      (roll >  ORB_SIDE_DEADZONE) orb.posT += dt;
  else if (roll < -ORB_SIDE_DEADZONE) orb.negT += dt;
  orb.pitchSumT += pitch * dt;
  orb.thrSumT  += throttle * dt;
  orb.thrT     += dt;

  orb.thrBucketSum += throttle * dt;  orb.thrBucketT += dt;
  orb.pitBSum += pitch * dt;  orb.yawBSum += aRate * dt;
  if (orb.thrBucketT >= ORB_THR_HIST_S) {
    orb.pitHist[orb.thrHistHead]  = orb.pitBSum  / orb.thrBucketT;
    orb.yawHist[orb.thrHistHead]  = orb.yawBSum  / orb.thrBucketT;
    orb.pitBSum = orb.yawBSum = 0;
    if (orb.pending) {
      orb.pendBuckets++;
      if (orb.pendBuckets >= 4) {
        float ry = 0, rp = 0;
        for (int i = 0; i < 4; i++) {
          int ix = (orb.thrHistHead - i + ORB_THR_HIST_N) % ORB_THR_HIST_N;
          ry += orb.yawHist[ix]; rp += orb.pitHist[ix];
        }
        ry /= 4; rp /= 4;
        if (fabs(ry - orb.pendRefYaw) <= ORB_RQ_YAWFRAC * orb.pendRefYaw && fabs(rp - orb.pendRefPitch) <= ORB_RQ_PITCH)
          orb.pending = false;
      }
    }
    orb.thrHist[orb.thrHistHead] = orb.thrBucketSum / orb.thrBucketT;
    orb.thrHistHead = (orb.thrHistHead + 1) % ORB_THR_HIST_N;
    if (orb.thrHistCount < ORB_THR_HIST_N) orb.thrHistCount++;
    orb.thrBucketSum = orb.thrBucketT = 0;
    orb.thrDevNow = false;
    if (orb.thrHistCount >= 16) {
      float recent = 0, older = 0;
      for (int i = 0; i < 4; i++)
        recent += orb.thrHist[(orb.thrHistHead - 1 - i + ORB_THR_HIST_N) % ORB_THR_HIST_N];
      for (int i = 8; i < orb.thrHistCount; i++)
        older += orb.thrHist[(orb.thrHistHead - 1 - i + ORB_THR_HIST_N) % ORB_THR_HIST_N];
      recent /= 4.0f;  older /= (float)(orb.thrHistCount - 8);
      orb.thrDevNow = (recent - older) > ORB_THR_DEV;
      orb.thrOlderMean = older;
      {
        float ry = 0, oy = 0;
        for (int i = 0; i < 4; i++) {
          int ix = (orb.thrHistHead - 1 - i + ORB_THR_HIST_N) % ORB_THR_HIST_N;
          ry += orb.yawHist[ix];
        }
        for (int i = 8; i < orb.thrHistCount; i++) {
          int ix = (orb.thrHistHead - 1 - i + ORB_THR_HIST_N) % ORB_THR_HIST_N;
          oy += orb.yawHist[ix];
        }
        int no = orb.thrHistCount - 8;
        ry /= 4; oy /= no;
        orb.depNow = false; orb.depWhy = 0;
        if (oy > 40.0f && (ry / oy) < ORB_DEP_YAWFRAC) { orb.depNow = true; orb.depWhy = "turn rate collapsed (flying off, not circling)"; }
        if (orb.showing) {
          if (ry > orb.refYaw) orb.refYaw += (ry - orb.refYaw) * 0.5f;
          else                 orb.refYaw -= (orb.refYaw - ry) * ORB_REF_DECAY;
          if (!orb.depNow && orb.refYaw > 40.0f && (ry / orb.refYaw) < ORB_DEP_YAWFRAC) {
            orb.depNow = true;  orb.depWhy = "turn rate fell well below the orbit's own (flying off, not circling)";
          }
        }
      }
    }
  }
  if (orb.showing && orb.thrDevNow) orb.thrDevMs += dt * 1000.0f;
  else orb.thrDevMs = 0;
  if (orb.showing && orb.depNow) orb.depMs += dt * 1000.0f; else orb.depMs = 0;
  if (orb.showing && orb.depMs >= ORB_DEP_MS) {
    float mb, cs, mp, mt;  orbMeans(mb, cs, mp, mt);
    orbNearMiss(orb.depWhy, mb, cs, mp, mt);
    orbReset();
    orb.startLockoutMs = nowMs + ORB_DEP_LOCK_MS;  orb.lockoutThrRef = -99999.0f;
    return;
  }
  if (orb.showing && varioFresh(nowMs) && fabs(varioMps) >= ORB_MAX_VARIO) orb.vsMs += dt * 1000.0f; else orb.vsMs = 0;
  if (orb.showing && orb.vsMs >= ORB_VARIO_MS) {
    float mb, cs, mp, mt;  orbMeans(mb, cs, mp, mt);
    orbNearMiss(varioMps > 0 ? "climbing away (not circling)" : "sinking away (not circling)", mb, cs, mp, mt);
    orbReset();
    orb.startLockoutMs = nowMs + ORB_DEP_LOCK_MS;  orb.lockoutThrRef = -99999.0f;
    return;
  }
  if (orb.showing && orb.thrDevMs >= ORB_THR_DEV_MS) {
    float mb, cs, mp, mt;  orbMeans(mb, cs, mp, mt);
    orbNearMiss("throttle left the orbit's own level (flying off, not circling)", mb, cs, mp, mt);
    float endRef = orb.thrOlderMean;
    orbReset();
    orb.startLockoutMs = nowMs + ORB_THR_LOCKOUT_MS;
    orb.lockoutThrRef  = endRef;
    return;
  }

  if (!orb.showing && orb.totalDeg >= ORB_SHOW_DEG) {
    float mb, cs, mp, mt;  orbMeans(mb, cs, mp, mt);
    bool bankOk = (mb >= ORB_MIN_BANK && cs >= ORB_BANK_CONSIST) ||
                  (mb >= ORB_MIN_BANK_FLOOR && orb.flatStreak >= ORB_FLAT_STREAK_LAPS) ||
                  (mb >= ORB_MIN_BANK_FLOOR && cs >= ORB_BANK_CONSIST);
    float sfL, cvL;  orbSmooth(nowMs, sfL, cvL);
    bool smoothL = !orb.unevenLap && ((orb.turnT < ORB_CV_MIN_TURN_S) || !orbIsOval(nowMs));
    unsigned long chunkMs = nowMs - orb.lapStartMs;
    bool showRateOk = (orb.acc >= 0.75f * ORB_SHOW_DEG) && (chunkMs > 0) &&
                      (orb.acc * 1000.0f / (float)chunkMs >= ORB_MIN_MEAN_RATE) && (orb.turnT * 1000.0f >= ORB_MIN_TURN_FRAC * (float)chunkMs);
    if (bankOk && mp >= ORB_MIN_PITCH && mt >= ORB_MIN_THROTTLE && smoothL && showRateOk) {
      orb.showing = true;  orb.trickSeenMs = trick.lastCompletedMs;
      if (trick.active && trick.category == CAT_YAW) resetTrick();
    }
  }
  if (orb.showing && (nowMs - orb.lastShowMs >= OSD_FRAME_REPEAT_MS) && ((int)orb.totalDeg != orb.lastShownDeg)) {
    orb.lastShownDeg = (int)orb.totalDeg;
    orb.lastShowMs   = nowMs;
    orbShowLive();
  }

  if (nowMs - orb.lapStartMs > ORB_MAX_LAP_MS) {
    float mb, cs, mp, mt;  orbMeans(mb, cs, mp, mt);
    orbNearMiss("too slow", mb, cs, mp, mt);
    if (!orb.showing) { orbReset(); orb.prevYaw = yaw; orb.havePrev = true; return; }
    orbNewLap(nowMs); return;
  }
  if (trick.lastCompletedMs >= orb.lapStartMs && trick.lastCompletedMs != 0) {
    orbNewLap(nowMs);  return;
  }

  if (orb.acc >= ORB_LAP_DEG) {
    float meanBank, consist, meanPitch, meanThr;  orbMeans(meanBank, consist, meanPitch, meanThr);
    unsigned long lapMs = nowMs - orb.lapStartMs;
    float meanRate = orb.acc * 1000.0f / (float)(lapMs ? lapMs : 1);
    float sfrac, rcv;  orbSmooth(nowMs, sfrac, rcv);
    bool bankStrict = (meanBank >= ORB_MIN_BANK) && (consist >= ORB_BANK_CONSIST);
    bool pitchOk = (meanPitch >= ORB_MIN_PITCH);
    bool thrOk   = (meanThr >= ORB_MIN_THROTTLE);
    bool rateOk  = (meanRate >= ORB_MIN_MEAN_RATE) && (orb.turnT * 1000.0f >= ORB_MIN_TURN_FRAC * (float)lapMs);
    bool smoothOk = !orbIsOval(nowMs);
    orb.unevenLap = !smoothOk;
    bool flatCandidate = !bankStrict && (meanBank >= ORB_MIN_BANK_FLOOR) && pitchOk && thrOk && rateOk && smoothOk;
    if (flatCandidate) orb.flatStreak++;
    else if (!pitchOk || !thrOk || !rateOk || !smoothOk) orb.flatStreak = 0;
    bool bankOk = bankStrict || (flatCandidate && orb.flatStreak >= ORB_FLAT_STREAK_LAPS);
    if (bankOk && pitchOk && thrOk && rateOk && smoothOk) {
      orb.proven = true;  orb.failedChunks = 0;
      osdTrickCount++;
      ledLanded();
      printComplete(orbTrickType(), lapMs, orb.acc, meanRate);
      LogBuf lb;
      lb.print(F("  orbit lap: thr ")); lb.print(meanThr, 0);
      lb.print(F(", bank ")); lb.print(meanBank, 0);
      lb.print(F(" deg (same side ")); lb.print(consist * 100.0f, 0);
      lb.print(F("%), pitch ")); lb.print(meanPitch, 0);
      lb.print(F(" deg, mean turn rate ")); lb.print(meanRate, 0);
      lb.print(F(" deg/s, straight ")); lb.print(sfrac * 100.0f, 0);
      lb.print(F("%, rate cv ")); lb.print(rcv, 2);
      lb.print(F(", turning ")); lb.print(orb.turnT * 100000.0f / (float)(lapMs ? lapMs : 1), 0); lb.print(F("% of the lap"));
      { float bsd, pk; orbBankSpread(bsd, pk); lb.print(F(", bank sd ")); lb.print(bsd, 1); lb.print(F(", peak/mean ")); lb.print(pk, 2); }
      lb.println();
      lb.out();
    } else {
      const char* why = (bankOk && pitchOk && thrOk && rateOk && !smoothOk) ? "uneven turn rate (an oval / racetrack, not a held circle)"
                       : !bankOk && !pitchOk && !thrOk ? "no bank, no forward pitch, throttle cut"
                       : !bankOk && !pitchOk           ? "no held bank AND no forward pitch"
                       : !bankOk && !thrOk             ? "no held bank AND throttle too low (cut, like a yaw spin)"
                       : !pitchOk && !thrOk             ? "no forward pitch AND throttle too low (cut, like a yaw spin)"
                       : !bankOk                        ? "no held bank (incidental heading drift, not a turn)"
                       : !pitchOk                        ? "no forward pitch (not actually translating around a circle)"
                       : !thrOk                          ? "throttle too low (cut, like a yaw spin)"
                                                          : "turning too slowly to be a real orbit (ordinary casual turn)";
      orbNearMiss(why, meanBank, consist, meanPitch, meanThr);
      if (orb.showing && !flatCandidate) {
        orb.failedChunks++;
        if (orb.proven || orb.failedChunks >= ORB_EARLY_FAIL_TOL) { orbReset(); return; }
      }
    }
    orbNewLap(nowMs);
  }
}

// ---- FIGURE 8 - orbit-style loops flown in ALTERNATING directions ----
const float         F8_MIN_LEG      = 200.0f;
const float         F8_MAX_LEG      = 450.0f;
const float         F8_REV_DEG      =  60.0f;
const float         F8_MIN_PITCH    =  10.0f;
const float         F8_MIN_THR      = 1150.0f;
const float         F8_MAX_RATE     = 250.0f;
const unsigned long F8_GAP_MS       =   1500;
const float         F8_MIN_LEG_RATE =   40.0f;
const unsigned long F8_MAX_LEG_MS   =   9000;

struct Fig8Obs {
  bool          active;
  float         base, ext, cur;
  int           dir;
  int           lastLobeSign;
  int           lobes;
  int           pairs;
  float         prevYaw;
  bool          havePrev;
  unsigned long lastOkMs, startMs, legStartMs, extMs;
} f8;

void fig8Reset() {
  f8.active = false;  f8.base = f8.ext = f8.cur = 0;  f8.dir = 0;
  f8.lastLobeSign = 0;  f8.lobes = 0;  f8.pairs = 0;
  f8.lastOkMs = f8.startMs = f8.legStartMs = f8.extMs = 0;
}

static void fig8LobeDone(float leg, unsigned long nowMs, unsigned long legMs) {
  float a = fabs(leg);
  int   sg = (leg > 0) ? 1 : -1;
  if (a < F8_MIN_LEG || a > F8_MAX_LEG) { f8.lobes = 0; f8.lastLobeSign = 0; return; }
  if (legMs > F8_MAX_LEG_MS || legMs == 0 || a * 1000.0f / (float)legMs < F8_MIN_LEG_RATE) { f8.lobes = 0; f8.lastLobeSign = 0; return; }
  if (f8.lastLobeSign == -sg) f8.lobes++;
  else                        f8.lobes = 1;
  f8.lastLobeSign = sg;
  if (f8.lobes >= 2 && (f8.lobes % 2) == 0) {
    f8.pairs++;
    if (trick.lastCompletedMs >= f8.startMs && osdTrickCount > 0 && f8.pairs == 1) {}
    osdTrickCount++;
    osdShow(TRICK_FIGURE_8);
    ledLanded();
    printComplete(TRICK_FIGURE_8, nowMs - f8.startMs, a, 0);
  }
}

bool fig8Busy() { return f8.active && f8.lobes >= 1; }

void fig8Update(unsigned long nowMs, float dt) {
  float dY = 0;
  bool  haveStep = f8.havePrev;
  if (haveStep) dY = angleDelta(yaw, f8.prevYaw);
  f8.prevYaw = yaw;  f8.havePrev = true;
  if (!haveStep) return;

  bool ok = (pitch >= F8_MIN_PITCH) && (fabs(pitch) < ORB_MAX_PITCH) && (fabs(roll) < ORB_MAX_ROLL) &&
            (throttle >= F8_MIN_THR) && (fabs(s_yaw) <= F8_MAX_RATE) && (fabs(dY) < 30.0f);
  if (!ok) {
    if (f8.active && (nowMs - f8.lastOkMs) > F8_GAP_MS) fig8Reset();
    return;
  }
  if (f8.active && trick.lastCompletedMs != 0 && trick.lastCompletedMs >= f8.startMs) fig8Reset();
  if (!f8.active) {
    f8.active = true;  f8.startMs = nowMs;  f8.base = f8.ext = f8.cur = 0;  f8.dir = 0;
    f8.lastLobeSign = 0;  f8.lobes = 0;  f8.pairs = 0;  f8.legStartMs = nowMs;  f8.extMs = nowMs;
  }
  f8.lastOkMs = nowMs;
  f8.cur += dY;
  if (f8.dir == 0) {
    if (fabs(f8.cur - f8.base) >= 40.0f) { f8.dir = (f8.cur > f8.base) ? 1 : -1; f8.ext = f8.cur; f8.extMs = nowMs; }
    return;
  }
  if (f8.dir * (f8.cur - f8.ext) > 0) { f8.ext = f8.cur; f8.extMs = nowMs; return; }
  if (f8.dir * (f8.ext - f8.cur) >= F8_REV_DEG) {
    fig8LobeDone(f8.ext - f8.base, nowMs, f8.extMs - f8.legStartMs);
    f8.base = f8.ext;  f8.dir = -f8.dir;  f8.ext = f8.cur;  f8.legStartMs = f8.extMs;  f8.extMs = nowMs;
  }
}

// ---- TRIPPY SPIN OBSERVER ----

static TrickType trippyTrickType() { return (trippy.dir > 0) ? TRICK_TRIPPY_SPIN_RIGHT : TRICK_TRIPPY_SPIN_LEFT; }

static void trippyShowLive() {
  char disp[OSD_FIELD_W + 6];
  fitLiveText(disp, sizeof(disp), trickName(trippyTrickType()), (long)trippy.totalDeg);
  osdShowSticky(disp);
}

void trippyReset() {
  bool wasShowing = trippy.showing;
  int  totalDeg    = (int)trippy.totalDeg;
  unsigned long endMs = millis();
  trippy.active = false;  trippy.dir = 0;  trippy.lastGoodMs = trippy.chunkStartMs = 0;
  trippy.acc = 0;  trippy.totalDeg = 0;  trippy.showing = false;
  trippy.lastShownDeg = -1;  trippy.lastShowMs = 0;  trippy.havePrev = false;
  trippy.wrongDirMs = 0;
  if (wasShowing) {
    osdEndSticky();
    trippy.yawSuppressUntilMs = endMs + TRIPPY_EXIT_COOLDOWN_MS;
    LogBuf lb;
    lb.print(F("  trippy spin ended: ")); lb.print(totalDeg); lb.println(F(" deg total"));
    lb.out();
  }
}

static void trippyNearMiss(const char* why) {
  if (fabs(trippy.acc) < 40.0f) return;
  LogBuf lb;
  lb.print(F("[TRIPPY] near-miss: ")); lb.print(why);
  lb.print(F("  turned ")); lb.print(fabs(trippy.acc), 0);
  lb.print(F(" / ")); lb.print(TRIPPY_MIN_DEG, 0); lb.println(F(" deg"));
  lb.out();
}

void trippyUpdate(unsigned long nowMs, float dt) {
  float dY = 0;
  bool  haveStep = trippy.havePrev;
  if (haveStep) dY = angleDelta(yaw, trippy.prevYaw);
  trippy.prevYaw = yaw;  trippy.havePrev = true;
  if (!haveStep) return;

  float aRate = fabs(dY) / (dt > 0.0f ? dt : 0.001f);
  int   sgn   = (dY > 0) ? 1 : -1;
  bool  spinning = (pitch < -TRIPPY_PITCH_MIN) && (aRate >= YAW_ENTRY_RATE * 0.35f) &&
                   (fabs(dY) < 30.0f) && (fabs(s_pitch) < FLIP_SUSTAIN_RATE);

  if (spinning && trippy.active && sgn != trippy.dir) {
    trippy.wrongDirMs += dt * 1000.0f;
    if (trippy.wrongDirMs < ORB_WRONG_DIR_MS) spinning = false;
    else {
      trippyReset();
      trippy.active = true;  trippy.dir = sgn;  trippy.chunkStartMs = nowMs;
      trippy.prevYaw = yaw;  trippy.havePrev = true;
    }
  } else {
    trippy.wrongDirMs = 0;
  }

  if (!spinning) {
    unsigned long gapLimit = trippy.showing ? TRIPPY_END_GAP_MS : TRIPPY_GAP_MS;
    if (trippy.active && (nowMs - trippy.lastGoodMs) > gapLimit) {
      trippyNearMiss("stopped spinning");
      trippyReset();
    }
    trippy.prevYaw = yaw;  trippy.havePrev = true;
    return;
  }
  if (!trippy.active) { trippy.active = true;  trippy.dir = sgn;  trippy.chunkStartMs = nowMs;  trippy.acc = 0; }
  trippy.lastGoodMs = nowMs;

  trippy.acc      += dY * (float)trippy.dir;
  trippy.totalDeg += fabs(dY);

  if (!trippy.showing && trippy.totalDeg >= TRIPPY_SHOW_DEG) {
    trippy.showing = true;
    if (trick.active && trick.category == CAT_YAW) resetTrick();
  }
  if (trippy.showing && (nowMs - trippy.lastShowMs >= OSD_FRAME_REPEAT_MS) && ((int)trippy.totalDeg != trippy.lastShownDeg)) {
    trippy.lastShownDeg = (int)trippy.totalDeg;
    trippy.lastShowMs   = nowMs;
    trippyShowLive();
  }

  if (trippy.acc >= TRIPPY_MIN_DEG) {
    TrickType shown = trippyTrickType();
    unsigned long chunkMs = nowMs - trippy.chunkStartMs;
    osdTrickCount++;
    ledLanded();
    printComplete(shown, chunkMs, trippy.acc, trippy.acc * 1000.0f / (float)(chunkMs ? chunkMs : 1));
    trippy.acc = 0;  trippy.chunkStartMs = nowMs;
  }
}

// ---- KNIFE EDGE / INVERTED HOLD - not a rotation, a HELD ATTITUDE ----
struct HoldObs {
  int           kind;
  unsigned long sinceMs;
  bool          announced;
  float         startRoll, startPitch, startYaw;
  unsigned long lastShowMs;
  long          lastShownMs;
  bool          showing;
} hold;

unsigned long lastKnifeEdgeMs = 0;
unsigned long lastStallMs     = 0;

void holdReset() {
  hold.kind = 0; hold.sinceMs = 0; hold.announced = false;
  hold.lastShowMs = 0; hold.lastShownMs = -1; hold.showing = false;
}

const float         UPSIDE_MAX_CAM_DIVE    = 38.0f;
const float         CAMERA_FALL_MPS        =  3.0f;  // m/s of descent that confirms the quad is falling
const float         CAMERA_DIVE_MAX_RATE   = 45.0f;
static float cameraDiveDeg();
static bool fallingNow(unsigned long nowMs) { return varioFresh(nowMs) && varioMps <= -CAMERA_FALL_MPS; }
static float cameraDiveDeg() {
  const float D2R = 0.01745329252f, tilt = CAMERA_TILT_DEG * D2R;
  float d = cosf(tilt) * sinf(pitch * D2R) - sinf(tilt) * cosf(pitch * D2R) * cosf(roll * D2R);
  if (d > 1.0f) d = 1.0f;  if (d < -1.0f) d = -1.0f;
  return asinf(d) / D2R;
}

void updateHolds(unsigned long nowMs) {
  if (throttle >= STALL_PUNCH_THR) lastHighThrottleMs = nowMs;
  bool recentPunch = (nowMs - lastHighThrottleMs) < STALL_PUNCH_MS;

  int kind = 0;
  bool quiet = false, level = false, steep = false, fixed = true, knifeThrOk = false;
  bool rollArmed = trick.active && trick.category == CAT_ROLL;
  if ((!trick.active || rollArmed) && (nowMs - trick.lastCompletedMs) >= HOLD_SUPPRESS_MS) {
    quiet = fabs(s_roll) < HOLD_QUIET_RATE && fabs(s_pitch) < HOLD_QUIET_RATE &&
            fabs(s_yaw)  < HOLD_QUIET_RATE;
    level = fabs(pitch) < HOLD_LEVEL_PITCH;
    steep = pitch < -STALL_PITCH_MIN && fabs(roll) < STALL_LEVEL_ROLL && recentPunch &&
            throttle < STALL_THR_MAX;
    knifeThrOk = throttle < KNIFE_THR_MAX;
    if (quiet) {
      float aRoll = fabs(roll);
      if      (fabs(pitch) < KNIFE_LEVEL_PITCH && knifeThrOk && aRoll >= KNIFE_ROLL_MIN && aRoll <= KNIFE_ROLL_MAX) kind = 1;
      else if (rollArmed) {}
      else if (level && aRoll >= INVERTED_ROLL_MIN && !(fallingNow(nowMs) && cameraDiveDeg() >= UPSIDE_MAX_CAM_DIVE)) {
        if (hold.kind == 2) {
          fixed = fabs(angleDelta(roll,  hold.startRoll))  < HOLD_FIXED_TOL &&
                  fabs(angleDelta(pitch, hold.startPitch)) < HOLD_FIXED_TOL &&
                  fabs(angleDelta(yaw,   hold.startYaw))   < HOLD_FIXED_TOL;
        }
        if (fixed) kind = 2;
      }
      else if (steep) kind = 3;
    }
  }
  if (kind == 1) lastKnifeEdgeMs = nowMs;
  if (kind == 3) lastStallMs     = nowMs;
  if (kind != hold.kind) {
    if (hold.kind != 0 && !hold.announced) {
      unsigned long dur = nowMs - hold.sinceMs;
      if (dur >= 250) {
        LogBuf lb;
        lb.print(F("[HOLD] near-miss: "));
        lb.print(hold.kind == 1 ? F("knife edge") : hold.kind == 2 ? F("upside down") : F("stall"));
        lb.print(F("  held ")); lb.print(dur); lb.print(F(" ms (needed "));
        lb.print(hold.kind == 1 ? KNIFE_HOLD_MS : hold.kind == 2 ? INVERTED_HOLD_MS : STALL_HOLD_MS);
        lb.print(F(" ms)  dropped: roll ")); lb.print(roll, 0);
        lb.print(F(" pitch ")); lb.print(pitch, 0);
        lb.print(F("  rate r/p/y ")); lb.print(s_roll, 0); lb.print(F("/"));
        lb.print(s_pitch, 0); lb.print(F("/")); lb.print(s_yaw, 0);
        lb.print(F("  (still ok? ")); lb.print(quiet ? 1 : 0);
        lb.print(F(" level ok? ")); lb.print(level ? 1 : 0);
        lb.print(F(" steep ok? ")); lb.print(steep ? 1 : 0);
        lb.print(F(" fixed ok? ")); lb.print(fixed ? 1 : 0);
        lb.print(F(" punch ok? ")); lb.print(recentPunch ? 1 : 0);
        lb.print(F(" thr ok? "));
        lb.print((hold.kind == 1 ? knifeThrOk : throttle < STALL_THR_MAX) ? 1 : 0);
        lb.println(F(")"));
        lb.out();
      }
    }
    if (hold.kind == 2 && hold.showing) {
      osdEndSticky();
      LogBuf lb;
      lb.print(F("  upside down ended: ")); lb.print(nowMs - hold.sinceMs); lb.println(F(" ms total"));
      lb.out();
    }
    hold.kind = kind; hold.sinceMs = nowMs; hold.announced = false;
    hold.lastShowMs = 0; hold.lastShownMs = -1; hold.showing = false;
    if (kind == 2) { hold.startRoll = roll; hold.startPitch = pitch; hold.startYaw = yaw; }
  }
  if (kind == 0) return;

  unsigned long need = (kind == 1) ? KNIFE_HOLD_MS : (kind == 2) ? INVERTED_HOLD_MS : STALL_HOLD_MS;
  if ((nowMs - hold.sinceMs) < need) return;

  if (!hold.announced) {
    hold.announced = true;
    osdTrickCount++;
    ledLanded();
    if (kind == 2) {
      printComplete(TRICK_INVERTED_HOLD, nowMs - hold.sinceMs, fabs(roll), 0);
      hold.showing = true;
    } else {
      TrickType t = (kind == 1) ? TRICK_KNIFE_EDGE : TRICK_STALL;
      osdShow(t);
      printComplete(t, nowMs - hold.sinceMs, (kind == 3) ? fabs(pitch) : fabs(roll), 0);
    }
  }
  if (kind == 2 && hold.showing) {
    unsigned long elapsed = nowMs - hold.sinceMs;
    if ((nowMs - hold.lastShowMs >= OSD_FRAME_REPEAT_MS) && (long)elapsed != hold.lastShownMs) {
      hold.lastShownMs = (long)elapsed;
      hold.lastShowMs  = nowMs;
      char disp[OSD_FIELD_W + 8];
      snprintf(disp, sizeof(disp), "UPSIDE DOWN %lu", elapsed);
      osdShowSticky(disp);
    }
  }
}

// A hang flip / hang roll replaces the UPSIDE DOWN! hold it passed through.
void takeBackInvertedHold(unsigned long sinceMs) {
  if (hold.kind == 2 && hold.announced && hold.sinceMs >= sinceMs && osdTrickCount > 0) {
    osdTrickCount--;
    printStreakTakeback(1, trickName(TRICK_INVERTED_HOLD));
  }
}

// ---- REVERSE LOOKBACK / HANG FRONTFLIP - a flip split in two by a short hold, INVERTED ----
const float         SF_ENTRY_RATE    =  140.0f;
const float         SF_HALF_MIN_DEG  =  125.0f;
const float         SF_HALF_MAX_DEG  =  235.0f;
const float         SF_MIN_STEP_RATE =   40.0f;
const unsigned long SF_HOLD_MIN_MS   =    150;
const unsigned long SF_HOLD_MAX_MS   =   2500;
const unsigned long SF_UPSIDE_SCORE_MS = 1000;  // once the UPSIDE DOWN! counter reaches this it is a hold, not a hang flip
const float         SF_ROLL_ABORT    =   90.0f;
const unsigned long SF_GAP_MS        =    650;
const unsigned long SF_MAX_MS        =   7000;

struct SplitFlipObs {
  bool          active;
  int           phase;
  int           dir;
  float         acc, half1, peak;
  unsigned long openMs, lastMoveMs;
  unsigned long upsideMs;
  bool          havePrevR;
  float         prevR[3][3];
} sf;
RateSmooth sfSmQ, sfSmP;

void splitFlipReset(const char* why);
void splitFlipReset(const char* why) {
  if (why && sf.phase >= 2) {
    LogBuf lb;
    lb.print(F("[SPLITFLIP] near-miss: ")); lb.print(why);
    lb.print(F("  phase ")); lb.print(sf.phase);
    lb.print(F(" dir ")); lb.print(sf.dir);
    lb.print(F(" half1 ")); lb.print(sf.half1, 0);
    lb.print(F(" acc ")); lb.println(sf.acc, 0);
    lb.out();
  }
  sf.active = false;  sf.phase = 0;  sf.dir = 0;  sf.acc = sf.half1 = sf.peak = 0;
  sf.openMs = sf.lastMoveMs = 0;  sf.upsideMs = 0;
}

void splitFlipUpdate(unsigned long nowMs, float dt) {
  float R[3][3], bp = 0, bq = 0, br = 0;
  hlMatrix(roll, pitch, yaw, R);
  if (!hlBodyStep(R, sf.prevR, sf.havePrevR, bp, bq, br)) return;
  float wq = sfSmQ.push(bq, dt);
  float wp = sfSmP.push(bp, dt);
  if (fabs(wq) < SF_MIN_STEP_RATE) wq = 0.0f;
  float aq = fabs(wq);
  int   sg = (wq > 0.0f) ? 1 : (wq < 0.0f ? -1 : 0);
  bool  invLevel = (fabs(roll) > HL_INVERT_ROLL)  && (fabs(pitch) < HL_LEVEL_PITCH);
  bool  upLevel  = (fabs(roll) < HL_UPRIGHT_ROLL) && (fabs(pitch) < HL_LEVEL_PITCH);

  if (!sf.active) {
    if (aq >= SF_ENTRY_RATE) {
      sf.active = true;  sf.phase = 1;  sf.dir = sg;
      sf.acc = aq * dt;  sf.half1 = 0;  sf.peak = aq;
      sf.openMs = nowMs;  sf.lastMoveMs = nowMs;
    }
    return;
  }
  if (aq > sf.peak) sf.peak = aq;
  if (fabs(wp) > SF_ROLL_ABORT)          { splitFlipReset(sf.phase >= 2 ? "roll in the middle (not a split flip)" : 0); return; }
  if ((nowMs - sf.openMs) > SF_MAX_MS) { splitFlipReset("timeout"); return; }
  if (sg != 0 && sg != sf.dir)        { splitFlipReset(sf.phase >= 2 ? "reversed (FLOP FLIP shape)" : 0); return; }

  if (sf.phase == 1) {
    if (sg != 0) {
      sf.acc += aq * dt;  sf.lastMoveMs = nowMs;
      if (sf.acc > SF_HALF_MAX_DEG) { splitFlipReset(0); return; }
    } else if ((nowMs - sf.lastMoveMs) >= SF_HOLD_MIN_MS) {
      if (sf.acc >= SF_HALF_MIN_DEG && sf.acc <= SF_HALF_MAX_DEG && invLevel) {
        sf.half1 = sf.acc;  sf.phase = 2;
      } else if ((nowMs - sf.lastMoveMs) >= SF_GAP_MS) {
        splitFlipReset(sf.acc >= SF_HALF_MIN_DEG ? "first half did not end inverted" : 0);
      }
    }
    return;
  }

  if (sf.phase == 2) {
    unsigned long held = nowMs - sf.lastMoveMs;
    if (hold.kind == 2 && hold.announced) { unsigned long c = nowMs - hold.sinceMs;  if (c > sf.upsideMs) sf.upsideMs = c; }
    if (sg == 0) {
      if (held > SF_HOLD_MAX_MS) splitFlipReset("hold too long (UPSIDE DOWN)");
      return;
    }
    if (aq >= SF_ENTRY_RATE) {
      if (sf.upsideMs >= SF_UPSIDE_SCORE_MS) { splitFlipReset("held upside down for a score of 1000+ - UPSIDE DOWN!, not a hang flip"); return; }
      sf.phase = 3;  sf.acc = aq * dt;  sf.lastMoveMs = nowMs;
    }
    return;
  }

  if (sg != 0) {
    sf.acc += aq * dt;  sf.lastMoveMs = nowMs;
    if (sf.acc > SF_HALF_MAX_DEG) { splitFlipReset("second half over-rotated"); return; }
  }
  if (sf.acc >= SF_HALF_MIN_DEG && upLevel && sg == 0 && (nowMs - sf.lastMoveMs) >= 50) {
    TrickType tt = (sf.dir > 0) ? TRICK_REVERSE_LOOKBACK : TRICK_INVERSE_LOOKBACK;
    retractLastCompletion(sf.openMs);
    takeBackInvertedHold(sf.openMs);
    announceTrick(tt, sf.openMs, nowMs, sf.half1 + sf.acc, sf.peak);
    splitFlipReset(0);
    return;
  }
  if ((nowMs - sf.lastMoveMs) >= SF_GAP_MS) splitFlipReset("second half stalled");
}

// ---- HANG ROLL - a roll split in two by a short hold, INVERTED ----
const float         HR_ENTRY_RATE    =  140.0f;
const float         HR_HALF_MIN_DEG  =  125.0f;
const float         HR_HALF_MAX_DEG  =  235.0f;
const float         HR_MIN_STEP_RATE =   40.0f;
const unsigned long HR_HOLD_MIN_MS   =    150;
const unsigned long HR_HOLD_MAX_MS   =   2100;
const float         HR_PITCH_ABORT   =   90.0f;
const unsigned long HR_GAP_MS        =    650;
const unsigned long HR_MAX_MS        =   7000;

struct HangRollObs {
  bool          active;
  int           phase;
  int           dir;
  float         acc, half1, peak;
  unsigned long openMs, lastMoveMs;
  bool          havePrevR;
  float         prevR[3][3];
} hr;
RateSmooth hrSmP, hrSmQ;

void hangRollReset(const char* why) {
  if (why && hr.phase >= 2) {
    LogBuf lb;
    lb.print(F("[HANGROLL] near-miss: ")); lb.print(why);
    lb.print(F("  phase ")); lb.print(hr.phase);
    lb.print(F(" dir ")); lb.print(hr.dir);
    lb.print(F(" half1 ")); lb.print(hr.half1, 0);
    lb.print(F(" acc ")); lb.println(hr.acc, 0);
    lb.out();
  }
  hr.active = false;  hr.phase = 0;  hr.dir = 0;  hr.acc = hr.half1 = hr.peak = 0;
  hr.openMs = hr.lastMoveMs = 0;
}

void hangRollUpdate(unsigned long nowMs, float dt) {
  float R[3][3], bp = 0, bq = 0, br = 0;
  hlMatrix(roll, pitch, yaw, R);
  if (!hlBodyStep(R, hr.prevR, hr.havePrevR, bp, bq, br)) return;
  float wp = hrSmP.push(bp, dt);
  float wq = hrSmQ.push(bq, dt);
  if (fabs(wp) < HR_MIN_STEP_RATE) wp = 0.0f;
  float ap = fabs(wp);
  int   sg = (wp > 0.0f) ? 1 : (wp < 0.0f ? -1 : 0);
  bool  invLevel = (fabs(roll) > HL_INVERT_ROLL)  && (fabs(pitch) < HL_LEVEL_PITCH);
  bool  upLevel  = (fabs(roll) < HL_UPRIGHT_ROLL) && (fabs(pitch) < HL_LEVEL_PITCH);

  if (!hr.active) {
    if (ap >= HR_ENTRY_RATE) {
      hr.active = true;  hr.phase = 1;  hr.dir = sg;
      hr.acc = ap * dt;  hr.half1 = 0;  hr.peak = ap;
      hr.openMs = nowMs;  hr.lastMoveMs = nowMs;
    }
    return;
  }
  if (ap > hr.peak) hr.peak = ap;
  if (fabs(wq) > HR_PITCH_ABORT)         { hangRollReset(0); return; }
  if ((nowMs - hr.openMs) > HR_MAX_MS) { hangRollReset("timeout"); return; }
  if (sg != 0 && sg != hr.dir)        { hangRollReset(0); return; }

  if (hr.phase == 1) {
    if (sg != 0) {
      hr.acc += ap * dt;  hr.lastMoveMs = nowMs;
      if (hr.acc > HR_HALF_MAX_DEG) { hangRollReset(0); return; }
    } else if ((nowMs - hr.lastMoveMs) >= HR_HOLD_MIN_MS) {
      if (hr.acc >= HR_HALF_MIN_DEG && hr.acc <= HR_HALF_MAX_DEG && invLevel) {
        hr.half1 = hr.acc;  hr.phase = 2;
      } else if ((nowMs - hr.lastMoveMs) >= HR_GAP_MS) {
        hangRollReset(hr.acc >= HR_HALF_MIN_DEG ? "first half did not end inverted" : 0);
      }
    }
    return;
  }

  if (hr.phase == 2) {
    unsigned long held = nowMs - hr.lastMoveMs;
    if (sg == 0) {
      if (held > HR_HOLD_MAX_MS) hangRollReset("hold too long (UPSIDE DOWN)");
      return;
    }
    if (ap >= HR_ENTRY_RATE) {
      hr.phase = 3;  hr.acc = ap * dt;  hr.lastMoveMs = nowMs;
    }
    return;
  }

  if (sg != 0) {
    hr.acc += ap * dt;  hr.lastMoveMs = nowMs;
    if (hr.acc > HR_HALF_MAX_DEG) { hangRollReset("second half over-rotated"); return; }
  }
  if (hr.acc >= HR_HALF_MIN_DEG && upLevel && sg == 0 && (nowMs - hr.lastMoveMs) >= 50) {
    retractLastCompletion(hr.openMs);
    takeBackInvertedHold(hr.openMs);
    announceTrick(TRICK_HANG_ROLL, hr.openMs, nowMs, hr.half1 + hr.acc, hr.peak);
    hangRollReset(0);
    return;
  }
  if ((nowMs - hr.lastMoveMs) >= HR_GAP_MS) hangRollReset("second half stalled");
}

// ---- YAW HANG (counted as LOOKBACK) - half a yaw spin, a pause, then the rest the SAME way ----
const float         YH_ENTRY_RATE    =  140.0f;
const float         YH_HALF_MIN_DEG  =  125.0f;
const float         YH_HALF_MAX_DEG  =  235.0f;
const float         YH_MIN_STEP_RATE =   40.0f;
const unsigned long YH_HOLD_MIN_MS   =    350;
const unsigned long YH_HOLD_MAX_MS   =   2500;
const float         YH_OTHER_RATE    =  150.0f;
const float         YH_LEVEL_DEG     =   30.0f;
const unsigned long YH_GAP_MS        =    650;
const unsigned long YH_MAX_MS        =   9000;

struct YawHangObs {
  bool          active;
  int           phase;
  int           dir;
  float         acc, half1, peak;
  unsigned long openMs, lastMoveMs;
} yh;

void yawHangReset(const char* why) {
  if (why && yh.phase >= 2) {
    LogBuf lb;
    lb.print(F("[YAWHANG] near-miss: ")); lb.print(why);
    lb.print(F("  phase ")); lb.print(yh.phase);
    lb.print(F(" half1 ")); lb.print(yh.half1, 0);
    lb.print(F(" acc ")); lb.println(yh.acc, 0);
    lb.out();
  }
  yh.active = false;  yh.phase = 0;  yh.dir = 0;  yh.acc = yh.half1 = yh.peak = 0;
  yh.openMs = yh.lastMoveMs = 0;
}

void yawHangUpdate(unsigned long nowMs, float dt) {
  if (fig8Busy()) { yawHangReset(0); return; }
  float wy = s_yaw;
  float ay = fabs(wy);
  int   sg = 0;
  if (ay >= YH_MIN_STEP_RATE) sg = (wy > 0.0f) ? 1 : -1; else ay = 0.0f;
  bool  levelNow = (fabs(roll) < YH_LEVEL_DEG) && (fabs(pitch) < YH_LEVEL_DEG);

  if (!yh.active) {
    if (ay >= YH_ENTRY_RATE && levelNow) {
      yh.active = true;  yh.phase = 1;  yh.dir = sg;
      yh.acc = ay * dt;  yh.half1 = 0;  yh.peak = ay;
      yh.openMs = nowMs;  yh.lastMoveMs = nowMs;
    }
    return;
  }
  if (ay > yh.peak) yh.peak = ay;
  if (fabs(s_roll) > YH_OTHER_RATE || fabs(s_pitch) > YH_OTHER_RATE) { yawHangReset(0); return; }
  if ((nowMs - yh.openMs) > YH_MAX_MS) { yawHangReset("timeout"); return; }
  if (sg != 0 && sg != yh.dir)         { yawHangReset(0); return; }

  if (yh.phase == 1) {
    if (sg != 0) {
      yh.acc += ay * dt;  yh.lastMoveMs = nowMs;
      if (yh.acc > YH_HALF_MAX_DEG) { yawHangReset(0); return; }
    } else if ((nowMs - yh.lastMoveMs) >= 150) {
      if (yh.acc >= YH_HALF_MIN_DEG && yh.acc <= YH_HALF_MAX_DEG && levelNow) {
        yh.half1 = yh.acc;  yh.phase = 2;
      } else if ((nowMs - yh.lastMoveMs) >= YH_GAP_MS) {
        yawHangReset(yh.acc >= YH_HALF_MIN_DEG ? "first half did not end level" : 0);
      }
    }
    return;
  }

  if (yh.phase == 2) {
    unsigned long held = nowMs - yh.lastMoveMs;
    if (sg == 0) {
      if (held > YH_HOLD_MAX_MS) yawHangReset("pause too long");
      return;
    }
    if (ay >= YH_ENTRY_RATE) {
      if (held < YH_HOLD_MIN_MS) { yawHangReset(0); return; }
      yh.phase = 3;  yh.acc = ay * dt;  yh.lastMoveMs = nowMs;
    }
    return;
  }

  if (sg != 0) {
    yh.acc += ay * dt;  yh.lastMoveMs = nowMs;
    if (yh.acc > YH_HALF_MAX_DEG) { yawHangReset("second half over-rotated"); return; }
  }
  if (yh.acc >= YH_HALF_MIN_DEG && levelNow && sg == 0 && (nowMs - yh.lastMoveMs) >= 50) {
    retractLastCompletion(yh.openMs);
    announceTrick(TRICK_LOOKBACK, yh.openMs, nowMs, yh.half1 + yh.acc, yh.peak);
    yawHangReset(0);
    return;
  }
  if ((nowMs - yh.lastMoveMs) >= YH_GAP_MS) yawHangReset("second half stalled");
}

// ---- DIVE OBSERVER ----
#define DIVE_VARIO_GATE        1
const float DIVE_START_DESCENT_MPS   = 5.0f;
const unsigned long DIVE_MIN_MS_BARO = 500;
const float DIVE_SUSTAIN_DESCENT_MPS = 2.5f;

struct DiveObs {
  float         minVario;
  bool          haveVario;
  bool          active;
  unsigned long startMs;
  unsigned long lastGoodMs;
  unsigned long lastShowMs;
  long          lastShownMs;
  bool          showing;
  bool          osdSent;
  bool          paused;
} dive;

unsigned long diveMinMs(unsigned long nowMs) {
#if DIVE_VARIO_GATE
  if (varioFresh(nowMs)) return DIVE_MIN_MS_BARO;
#endif
  return DIVE_MIN_MS;
}

void diveReset() {
  dive.active = false;  dive.startMs = 0;  dive.lastGoodMs = 0;
  dive.lastShowMs = 0;  dive.lastShownMs = -1;  dive.showing = false;  dive.osdSent = false;  dive.paused = false;
  dive.minVario = 0.0f;  dive.haveVario = false;
}

static void diveShowLive(unsigned long elapsedMs) {
  char disp[OSD_FIELD_W + 6];
  snprintf(disp, sizeof(disp), "DIVE %lu", elapsedMs);
  osdShowSticky(disp);
}

void diveFinalize() {
  unsigned long total = dive.lastGoodMs - dive.startMs;
  if (!dive.osdSent) {
    LogBuf lb;
    lb.print(F("[DIVE] near-miss: never reached the OSD  qualified ")); lb.print(total); lb.println(F(" ms"));
    lb.out();
    return;
  }
  osdTrickCount++;
  osdEndSticky();
  ledLanded();
  printComplete(TRICK_DIVE, total, 0, 0);
  if (dive.haveVario) {
    LogBuf lb;
    lb.print(F("[DIVE] peak descent ")); lb.print(-dive.minVario, 1); lb.println(F(" m/s (barometer vario)"));
    lb.out();
  }
}

void diveUpdate(unsigned long nowMs) {
  if (juicyFlickCompletedMs != 0) { diveReset(); juicyFlickCompletedMs = 0; }

  if (dive.active && !dive.paused && !dive.showing && (nowMs - dive.startMs) >= diveMinMs(nowMs)) dive.showing = true;

  if (tornado.active) {
    if (tornado.showing) {
      if (dive.showing) diveFinalize();
      diveReset();
    }
    return;
  }

  if (hl.open && hl.accP > 30.0f && hl.accR > 30.0f && hl.sgnP < 0.0f) return;

  if (dive.active && trick.lastCompletedMs != 0 && trick.lastCompletedMs >= dive.startMs) {
    bool nestedInsideBasicTrick = (basicCompletedMs == trick.lastCompletedMs) &&
                                  (basicCompletedStartMs <= dive.startMs);
    if (dive.showing && !nestedInsideBasicTrick) diveFinalize();
    diveReset();
    return;
  }

  bool  alreadyRunning = dive.active && !dive.paused;
  float thrGate   = alreadyRunning ? DIVE_THR_SUSTAIN      : DIVE_THR_MAX;
  float pitchGate = alreadyRunning ? DIVE_SUSTAIN_PITCH_DOWN : DIVE_MIN_PITCH_DOWN;
  float divePitch = pitch;
  if (cosf(roll * 0.01745329252f) < 0.0f && fallingNow(nowMs) &&
      fabs(s_roll) < CAMERA_DIVE_MAX_RATE && fabs(s_pitch) < CAMERA_DIVE_MAX_RATE && fabs(s_yaw) < CAMERA_DIVE_MAX_RATE) {
    float cd = cameraDiveDeg();  if (cd > divePitch) divePitch = cd;
  }
  bool qualifies = (throttle < thrGate) && (divePitch > pitchGate);
#if DIVE_VARIO_GATE
  if (varioFresh(nowMs))
    qualifies = qualifies && (varioMps <= -(alreadyRunning ? DIVE_SUSTAIN_DESCENT_MPS : DIVE_START_DESCENT_MPS));
#endif
  bool pausedByKnife = (nowMs - lastKnifeEdgeMs) < DIVE_KNIFE_COOLDOWN_MS;

  if (qualifies && pausedByKnife) {
    dive.active = true;
    dive.paused = true;
    dive.lastGoodMs = nowMs;
  } else if (qualifies) {
    if (!dive.active || dive.paused) {
      bool recentStall = (nowMs - lastStallMs) < DIVE_STALL_PRIME_MS;
      dive.active = true; dive.startMs = nowMs; dive.lastShownMs = -1;
      dive.showing = recentStall;
    }
    dive.paused = false;
    dive.lastGoodMs = nowMs;
    if (varioFresh(nowMs)) {
      if (!dive.haveVario || varioMps < dive.minVario) dive.minVario = varioMps;
      dive.haveVario = true;
    }
    unsigned long elapsed = nowMs - dive.startMs;
    if (dive.showing) {
      if ((nowMs - dive.lastShowMs >= OSD_FRAME_REPEAT_MS) && (long)elapsed != dive.lastShownMs) {
        dive.lastShownMs = (long)elapsed;
        dive.lastShowMs  = nowMs;
        dive.osdSent     = true;
        diveShowLive(elapsed);
      }
    }
  } else if (dive.active && (nowMs - dive.lastGoodMs) > DIVE_GAP_MS) {
    if (dive.showing) {
      diveFinalize();
    } else {
      LogBuf lb;
      lb.print(F("[DIVE] near-miss: too short  held ")); lb.print(nowMs - dive.startMs);
      lb.print(F(" ms (need ")); lb.print(diveMinMs(nowMs)); lb.print(F(")"));
      if (dive.haveVario) { lb.print(F("  peak descent ")); lb.print(-dive.minVario, 1); lb.print(F(" m/s")); }
      lb.println();
      lb.out();
    }
    diveReset();
  }
}

// ---- ROCKET PUNCH - full-throttle punch straight up ----
const float         ROCKET_THR_START     = 1950.0f;  // 95% throttle to start
const float         ROCKET_THR_SUSTAIN   = 1900.0f;
const float         ROCKET_UPZ_START     =    0.90f;  // cos(roll)*cos(pitch): thrust within ~26 deg of vertical to start
const float         ROCKET_UPZ_SUSTAIN   =    0.80f;
const float         ROCKET_MAX_RATE      =  100.0f;
const float         ROCKET_MIN_CLIMB_MPS =    3.0f;
const unsigned long ROCKET_MIN_MS        =    500;
const unsigned long ROCKET_GAP_MS        =    300;

struct RocketObs {
  bool          active, showing, climbSeen;
  unsigned long startMs, lastGoodMs, lastShowMs;
  long          lastShownMs;
  float         peakClimb;
} rocket;

void rocketReset() {
  rocket.active = false;  rocket.showing = false;  rocket.climbSeen = false;
  rocket.startMs = rocket.lastGoodMs = rocket.lastShowMs = 0;
  rocket.lastShownMs = -1;  rocket.peakClimb = 0.0f;
}

void rocketUpdate(unsigned long nowMs) {
  bool running = rocket.active;
  bool calm = (fabs(s_roll) < ROCKET_MAX_RATE) && (fabs(s_pitch) < ROCKET_MAX_RATE) && (fabs(s_yaw) < ROCKET_MAX_RATE);
  float upz = cosf(roll * 0.01745329252f) * cosf(pitch * 0.01745329252f);
  bool qualifies = calm && (throttle >= (running ? ROCKET_THR_SUSTAIN : ROCKET_THR_START)) &&
                   (upz >= (running ? ROCKET_UPZ_SUSTAIN : ROCKET_UPZ_START));
  if (qualifies) {
    if (!rocket.active) { rocketReset(); rocket.active = true; rocket.startMs = nowMs; }
    rocket.lastGoodMs = nowMs;
    bool haveVario = varioFresh(nowMs);
    if (haveVario) {
      if (varioMps > rocket.peakClimb) rocket.peakClimb = varioMps;
      if (varioMps >= ROCKET_MIN_CLIMB_MPS) rocket.climbSeen = true;
    }
    unsigned long el = nowMs - rocket.startMs;
    if (!rocket.showing && el >= ROCKET_MIN_MS && (!haveVario || rocket.climbSeen)) rocket.showing = true;
    if (rocket.showing && (nowMs - rocket.lastShowMs >= OSD_FRAME_REPEAT_MS) && (long)el != rocket.lastShownMs) {
      rocket.lastShownMs = (long)el;  rocket.lastShowMs = nowMs;
      char disp[OSD_FIELD_W + 6];
      snprintf(disp, sizeof(disp), "ROCKET %lu", el);
      osdShowSticky(disp);
    }
  } else if (rocket.active && (nowMs - rocket.lastGoodMs) > ROCKET_GAP_MS) {
    unsigned long total = rocket.lastGoodMs - rocket.startMs;
    if (rocket.showing) {
      osdTrickCount++;
      osdEndSticky();
      ledLanded();
      printComplete(TRICK_ROCKET_PUNCH, total, 0, 0);
      LogBuf lb;
      lb.print(F("[ROCKET] held ")); lb.print(total); lb.print(F(" ms, peak climb ")); lb.print(rocket.peakClimb, 1); lb.println(F(" m/s"));
      lb.out();
    } else if (total >= 300) {
      LogBuf lb;
      lb.print(F("[ROCKET] near-miss: "));
      lb.print(total < ROCKET_MIN_MS ? F("too short  held ") : F("no climb on the barometer  held "));
      lb.print(total); lb.println(F(" ms"));
      lb.out();
    }
    rocketReset();
  }
}

// ---- VANNY ROLL - a ~180 deg yaw snap, then a ~360 deg roll ----
const float         VANNY_YAW_ENTRY_RATE = 120.0f;
const float         VANNY_OPEN_MAX_BANK  =  50.0f;
const float         VANNY_OPEN_MAX_ROLLR = 100.0f;
const float         VANNY_YAW_MIN_DEG    = 140.0f;
const float         VANNY_YAW_MAX_DEG    = 250.0f;
const float         VANNY_YAW_STOP_RATE  =  60.0f;
const unsigned long VANNY_YAW_STOP_MS    =  300;
const float         VANNY_ROLL_RATE      =  60.0f;
const float         VANNY_ROLL_MIN_DEG   = 300.0f;
const float         VANNY_ROLL_MAX_DEG   = 1130.0f;
const float         VANNY_ROLL_END_RATE  = 100.0f;
const unsigned long VANNY_ROLL_END_MS    =   60;
const unsigned long VANNY_LINK_MS        =  700;
const unsigned long VANNY_YAW_SNAP_MS    =  950;
const float         VANNY_YAW_MIN_PEAK   =  210.0f;
const float         VANNY_ROLL_MIN_PEAK  =  450.0f;
const unsigned long VANNY_ROLL_MAX_MS    = 1600;
const unsigned long VANNY_MAX_MS         = 6000;
const float         VANNY_MAX_ALT_M      =   15.0f;

struct VannyObs {
  bool          active;
  float         yawNet, rollNet, yawPeak, rollPeak;
  unsigned long openMs, yawDoneMs, lastYawMs, quietMs, rollStartMs;
} vanny;

bool          vannyWaitQuiet = false;
TrickType     vannyHeldRoll = TRICK_NONE;
unsigned long vannyHeldMs   = 0;

void vannyReleaseRoll() {
  if (vannyHeldRoll != TRICK_NONE) { TrickType t = vannyHeldRoll;  vannyHeldRoll = TRICK_NONE;  osdShow(t); }
}

void vannyReset(const char* why) {
  vannyReleaseRoll();
  if (why) vannyWaitQuiet = true;
  if (why && vanny.active && fabs(vanny.yawNet) >= VANNY_YAW_MIN_DEG && fabs(vanny.rollNet) >= 100.0f) {
    LogBuf lb;
    lb.print(F("[VANNY] near-miss: ")); lb.print(why);
    lb.print(F("  yaw ")); lb.print(vanny.yawNet, 0);
    lb.print(F(" roll ")); lb.print(vanny.rollNet, 0);
    lb.print(F(" alt ")); if (varioFresh(millis())) lb.print((float)altCmEst / 100.0f, 1); else lb.print(F("n/a"));
    lb.println(F(" m"));
    lb.out();
  }
  vanny.active = false;  vanny.yawNet = vanny.rollNet = vanny.yawPeak = vanny.rollPeak = 0.0f;
  vanny.openMs = vanny.yawDoneMs = vanny.lastYawMs = vanny.quietMs = vanny.rollStartMs = 0;
}

bool vannyPending() {
  return vanny.active && vanny.yawDoneMs != 0 && vanny.yawNet * vanny.rollNet < 0.0f &&
         fabs(vanny.rollNet) >= 200.0f && vanny.rollPeak >= VANNY_ROLL_MIN_PEAK;
}

void vannyHoldRoll(TrickType t, unsigned long nowMs) {
  vannyHeldRoll = t;  vannyHeldMs = nowMs;
}

void vannyUpdate(unsigned long nowMs, float dt) {
  if (vannyHeldRoll != TRICK_NONE && (nowMs - vannyHeldMs) > 400) vannyReleaseRoll();
  if (!vanny.active) {
    if (vannyWaitQuiet) {
      if (fabs(s_yaw) < VANNY_YAW_STOP_RATE) vannyWaitQuiet = false;
      return;
    }
    if (fabs(s_yaw) >= VANNY_YAW_ENTRY_RATE && fabs(roll) < VANNY_OPEN_MAX_BANK && fabs(s_roll) < VANNY_OPEN_MAX_ROLLR) {
      vannyReset(0);
      vanny.active = true;  vanny.openMs = nowMs;  vanny.lastYawMs = nowMs;
      vanny.yawNet = s_yaw * dt;  vanny.yawPeak = fabs(s_yaw);
    }
    return;
  }

  if (fabs(s_yaw) >= 40.0f) vanny.yawNet += s_yaw * dt;
  if (fabs(s_yaw) >= VANNY_YAW_STOP_RATE) vanny.lastYawMs = nowMs;
  if (fabs(s_roll) >= VANNY_ROLL_RATE) vanny.rollNet += s_roll * dt;
  if (fabs(s_yaw) > vanny.yawPeak) vanny.yawPeak = fabs(s_yaw);
  if (fabs(s_roll) > vanny.rollPeak) vanny.rollPeak = fabs(s_roll);
  if (vanny.rollStartMs == 0 && fabs(s_roll) >= 120.0f) vanny.rollStartMs = nowMs;

  bool yawDone = fabs(vanny.yawNet) >= VANNY_YAW_MIN_DEG;
  if (yawDone && vanny.yawDoneMs == 0) {
    vanny.yawDoneMs = nowMs;
    if ((nowMs - vanny.openMs) > VANNY_YAW_SNAP_MS) { vannyReset("yaw too slow - a casual turn-round, not a snap"); return; }
    if (vanny.yawPeak < VANNY_YAW_MIN_PEAK) { vannyReset("yaw too gentle - not a snap"); return; }
  }

  if (fabs(vanny.yawNet) > VANNY_YAW_MAX_DEG)  { vannyReset("yaw overshot - a spin, not a 180"); return; }
  if (fabs(vanny.rollNet) > VANNY_ROLL_MAX_DEG) { vannyReset("roll overshot - more than three rolls"); return; }
  if (!yawDone && (nowMs - vanny.lastYawMs) >= VANNY_YAW_STOP_MS) { vannyReset("yaw fizzled before 180"); return; }
  if (yawDone && fabs(vanny.rollNet) < 60.0f && (nowMs - vanny.yawDoneMs) > VANNY_LINK_MS) { vannyReset("no roll after the snap"); return; }
  if ((nowMs - vanny.openMs) > VANNY_MAX_MS) { vannyReset("timeout"); return; }

  if (yawDone && fabs(vanny.rollNet) >= VANNY_ROLL_MIN_DEG) {
    if (fabs(s_roll) < VANNY_ROLL_END_RATE) { if (vanny.quietMs == 0) vanny.quietMs = nowMs; }
    else vanny.quietMs = 0;
    if (vanny.quietMs != 0 && (nowMs - vanny.quietMs) >= VANNY_ROLL_END_MS) {
      if (vanny.yawNet * vanny.rollNet >= 0.0f) { vannyReset("same-direction roll (a pirouette roll, not a vanny)"); return; }
      if (vanny.rollPeak < VANNY_ROLL_MIN_PEAK) { vannyReset("roll too gentle - not a snap"); return; }
      if (vanny.rollStartMs != 0 && (nowMs - vanny.rollStartMs) > VANNY_ROLL_MAX_MS) { vannyReset("roll too slow - not a snap"); return; }
      if (varioFresh(nowMs) && (float)altCmEst / 100.0f > VANNY_MAX_ALT_M) { vannyReset("too high for a vanny roll"); return; }
      retractLastCompletion(vanny.openMs);
      vannyHeldRoll = TRICK_NONE;
      announceTrick(TRICK_VANNY_ROLL, vanny.openMs, nowMs, fabs(vanny.yawNet) + fabs(vanny.rollNet), vanny.rollPeak);
      { LogBuf lb;  lb.print(F("[VANNY] yaw ")); lb.print(vanny.yawNet, 0); lb.print(F(" roll ")); lb.print(vanny.rollNet, 0); lb.println();  lb.out(); }
      vannyReset(0);
    }
  }
}

// ---- BACKWARDS FLIGHT - pitched back, travelling backwards steadily ----
const float         BACK_PITCH_START   =  -9.0f;
const float         BACK_PITCH_SUSTAIN =  -6.0f;
const float         BACK_PITCH_MAX     = -60.0f;
const float         BACK_MAX_BANK      =  30.0f;
const float         BACK_MAX_RATE      =  40.0f;
const float         BACK_MIN_THR       = 1100.0f;
const float         BACK_MAX_THR_START = 1800.0f;  // only a medium throttle: high throttle is a ROCKET PUNCH or a climb
const float         BACK_MAX_THR_RUN   = 1900.0f;
const unsigned long BACK_MIN_MS        = 1500;
const unsigned long BACK_GAP_MS        =  600;  // a dropout shorter than this (a twitch, a throttle blip) does not end the hold

struct BackObs {
  bool          active, showing;
  unsigned long startMs, lastGoodMs, lastShowMs;
  long          lastShownMs;
  float         pitchSum;  unsigned long pitchN;
  unsigned long goodMs;
} back;

struct BackNear {
  float ms, rateBadMs, thrBadMs, bankBadMs, rateMax, thrMin, thrMax;
  unsigned long lastMs, outMs;
  bool  open;
} backNear;

void backNearReset() { memset(&backNear, 0, sizeof(backNear)); backNear.thrMin = 9999.0f; }

void backReset() {
  back.active = false;  back.showing = false;
  back.startMs = back.lastGoodMs = back.lastShowMs = 0;
  back.lastShownMs = -1;  back.pitchSum = 0.0f;  back.pitchN = 0;  back.goodMs = 0;
}

void backUpdate(unsigned long nowMs) {
  bool run = back.active;
  float rateMax = run ? 60.0f : BACK_MAX_RATE;
  bool calm = (fabs(s_roll) < rateMax) && (fabs(s_pitch) < rateMax) && (fabs(s_yaw) < rateMax);
  bool qualifies = calm && (throttle >= BACK_MIN_THR) && (throttle <= (run ? BACK_MAX_THR_RUN : BACK_MAX_THR_START)) && !rocket.active &&
                   (fabs(roll) < (run ? 40.0f : BACK_MAX_BANK)) &&
                   (pitch <= (run ? BACK_PITCH_SUSTAIN : BACK_PITCH_START)) && (pitch >= BACK_PITCH_MAX);
  {
    bool pitchOk = (pitch <= BACK_PITCH_START) && (pitch >= BACK_PITCH_MAX);
    float dtMs = backNear.lastMs ? (float)(nowMs - backNear.lastMs) : 0.0f;
    if (dtMs > 100.0f) dtMs = 100.0f;
    backNear.lastMs = nowMs;
    if (qualifies || back.active) {
      backNearReset();
    } else if (pitchOk) {
      backNear.open = true;  backNear.outMs = 0;  backNear.ms += dtMs;
      float mr = max(fabs(s_roll), max(fabs(s_pitch), fabs(s_yaw)));
      if (mr >= rateMax)                                  backNear.rateBadMs += dtMs;
      if (throttle < BACK_MIN_THR || throttle > BACK_MAX_THR_START) backNear.thrBadMs += dtMs;
      if (fabs(roll) >= BACK_MAX_BANK)                    backNear.bankBadMs += dtMs;
      if (mr > backNear.rateMax) backNear.rateMax = mr;
      if (throttle < backNear.thrMin) backNear.thrMin = throttle;
      if (throttle > backNear.thrMax) backNear.thrMax = throttle;
    } else if (backNear.open) {
      if (backNear.outMs == 0) backNear.outMs = nowMs;
      if (nowMs - backNear.outMs > 400) {
        if (backNear.ms >= 800.0f) {
          LogBuf lb;
          lb.print(F("[BACKWARDS] near-miss: nose-up ")); lb.print((int)backNear.ms);
          lb.print(F(" ms but never steady/medium: rate too high ")); lb.print((int)(100.0f * backNear.rateBadMs / backNear.ms));
          lb.print(F("% (peak ")); lb.print(backNear.rateMax, 0);
          lb.print(F(" deg/s), throttle out of range ")); lb.print((int)(100.0f * backNear.thrBadMs / backNear.ms));
          lb.print(F("% (")); lb.print(backNear.thrMin, 0); lb.print(F("-")); lb.print(backNear.thrMax, 0);
          lb.print(F(" us), banked ")); lb.print((int)(100.0f * backNear.bankBadMs / backNear.ms));
          lb.println(F("%"));
          lb.out();
        }
        backNearReset();
      }
    }
  }
  if (qualifies) {
    if (!back.active) { backReset(); back.active = true; back.startMs = nowMs; back.lastGoodMs = nowMs; }
    { unsigned long d = nowMs - back.lastGoodMs;  back.goodMs += (d > 100) ? 100 : d; }
    back.lastGoodMs = nowMs;
    back.pitchSum += pitch;  back.pitchN++;
    unsigned long el = nowMs - back.startMs;
    if (!back.showing && back.goodMs >= BACK_MIN_MS) {
      back.showing = true;
      osdTrickCount++;
      ledLanded();
      printComplete(TRICK_BACKWARDS, el, 0, 0);
    }
    if (back.showing && (nowMs - back.lastShowMs >= OSD_FRAME_REPEAT_MS) && (long)el != back.lastShownMs) {
      back.lastShownMs = (long)el;  back.lastShowMs = nowMs;
      char disp[OSD_FIELD_W + 6];
      snprintf(disp, sizeof(disp), "BACKWARDS %lu", el);
      osdShowSticky(disp);
    }
  } else if (back.active && (nowMs - back.lastGoodMs) > BACK_GAP_MS) {
    unsigned long total = back.lastGoodMs - back.startMs;
    float meanPitch = back.pitchN ? back.pitchSum / (float)back.pitchN : 0.0f;
    if (back.showing) {
      osdEndSticky();
      LogBuf lb;
      lb.print(F("[BACKWARDS] held ")); lb.print(total); lb.print(F(" ms, mean pitch ")); lb.print(meanPitch, 0); lb.println(F(" deg"));
      lb.out();
    } else if (total >= 800) {
      LogBuf lb;
      lb.print(F("[BACKWARDS] near-miss: too short  held ")); lb.print(total); lb.print(F(" ms, mean pitch ")); lb.print(meanPitch, 0); lb.println(F(" deg"));
      lb.out();
    }
    backReset();
  }
}

// ---- TORNADO DIVE OBSERVER ----

void tornadoReset() {
  bool wasShowing = tornado.showing;
  int  revCount    = tornado.revCount;
  tornado.active = false;  tornado.dir = 0;  tornado.startMs = 0;  tornado.lastGoodMs = 0;
  tornado.rollAcc = 0;  tornado.revCount = 0;  tornado.showing = false;  tornado.havePrev = false;
  tornado.wrongDirMs = 0;
  if (wasShowing) {
    tornadoEndedMs = millis();
    osdEndSticky();
    LogBuf lb;
    lb.print(F("  tornado dive ended: ")); lb.print(revCount); lb.println(F(" revolution(s) total"));
    lb.out();
  }
}

const float TORNADO_MIN_PITCH_DOWN = 45.0f;
void tornadoUpdate(unsigned long nowMs, float dt) {
  float R[3][3], bp = 0, bq = 0, br = 0;
  hlMatrix(roll, pitch, yaw, R);
  bool haveStep = hlBodyStep(R, tornado.prevR, tornado.havePrev, bp, bq, br);
  if (!haveStep) return;

  bool  diving = (pitch > TORNADO_MIN_PITCH_DOWN) && (throttle < TORNADO_THR_MAX);
  if (diving) { if (tornado.divingSinceMs == 0) tornado.divingSinceMs = nowMs; }
  else          tornado.divingSinceMs = 0;
  bool  divingSettled = diving && (nowMs - tornado.divingSinceMs) >= TORNADO_DIVE_SETTLE_MS;
  float aRate  = fabs(bp) / (dt > 0.0f ? dt : 0.001f);
  int   sgn    = (bp > 0) ? 1 : -1;
  bool  rolling = divingSettled && (aRate >= TORNADO_ROLL_RATE_MIN) && (fabs(bp) < 30.0f);

  if (rolling && tornado.active && sgn != tornado.dir) {
    tornado.wrongDirMs += dt * 1000.0f;
    if (tornado.wrongDirMs < TORNADO_WRONG_DIR_MS) rolling = false;
    else {
      LogBuf lb;
      lb.print(F("[TORNADO] near-miss: reversal  rev ")); lb.print(tornado.revCount);
      lb.print(F(" roll ")); lb.print(roll, 0); lb.print(F(" pitch ")); lb.print(pitch, 0);
      lb.println(); lb.out();
      tornadoReset();
      tornado.active = true;  tornado.dir = sgn;  tornado.startMs = nowMs;
      tornado.havePrev = true;
    }
  } else {
    tornado.wrongDirMs = 0;
  }

  if (!rolling) {
    if (tornado.active && (nowMs - tornado.lastGoodMs) > TORNADO_GAP_MS) {
      LogBuf lb;
      lb.print(F("[TORNADO] near-miss: stopped rolling  rev ")); lb.print(tornado.revCount);
      lb.print(F(" acc ")); lb.print(tornado.rollAcc, 0);
      lb.print(F(" diving? ")); lb.print(diving ? 1 : 0);
      lb.print(F(" rate ")); lb.print(aRate, 0); lb.print(F(" pitch ")); lb.print(pitch, 0);
      lb.print(F(" thr ")); lb.print(throttle, 0);
      lb.println(); lb.out();
      tornadoReset();
    }
    return;
  }
  if (!tornado.active) { tornado.active = true;  tornado.dir = sgn;  tornado.startMs = nowMs; }
  tornado.lastGoodMs = nowMs;

  if (nowMs - tornado.startMs > TORNADO_MAX_REV_MS) {
    LogBuf lb;
    lb.print(F("[TORNADO] near-miss: too slow  rev ")); lb.print(tornado.revCount);
    lb.print(F(" acc ")); lb.print(tornado.rollAcc, 0);
    lb.println();
    lb.out();
    tornado.rollAcc = 0;
    tornado.startMs = nowMs;
  }

  tornado.rollAcc += bp * (float)tornado.dir;

  if (tornado.rollAcc >= TORNADO_REV_DEG) {
    tornado.rollAcc -= 360.0f;
    tornado.revCount++;
    if (!tornado.showing && trick.active && (trick.category == CAT_ROLL || trick.category == CAT_YAW)) resetTrick();
    tornado.showing = true;
    osdTrickCount++;
    ledLanded();
    printComplete(TRICK_TORNADO_DIVE, nowMs - tornado.startMs, (float)tornado.revCount, 0);
    tornado.startMs = nowMs;
    char disp[OSD_FIELD_W + 6];
    if (tornado.revCount == 1) strcpy(disp, "TORNADO DIVE");
    else snprintf(disp, sizeof(disp), "TORNADO DIVE %d", tornado.revCount);
    osdShowSticky(disp);
  }
}

void updateTrickDetection(unsigned long nowMs, float dt) {
  hlUpdate(nowMs, dt);
  flipFlopsUpdate(nowMs, dt);
  lookbackUpdate(nowMs, dt);
  splitFlipUpdate(nowMs, dt);
  hangRollUpdate(nowMs, dt);
  yawHangUpdate(nowMs, dt);
  cartwheelUpdate(nowMs, dt);
  rubiksUpdate(nowMs, dt);
  vannyUpdate(nowMs, dt);
  orbUpdate(nowMs, dt);
  fig8Update(nowMs, dt);
  trippyUpdate(nowMs, dt);
  updateHolds(nowMs);
  tornadoUpdate(nowMs, dt);
  diveUpdate(nowMs);
  rocketUpdate(nowMs);
  backUpdate(nowMs);
  updateBasicTricks(nowMs, dt);
  streaksUpdate(nowMs, dt);
}

// ---- MSP PARSER - MSP v1 replies only ($M>) ----
#define MSP_ATTITUDE  108
#define MSP_RC        105
#define MSP_STATUS    101
#define MSP_ALTITUDE  109

const uint8_t REQ_ATTITUDE[] = {'$', 'M', '<', 0, 108, 108};
const uint8_t REQ_RC[]       = {'$', 'M', '<', 0, 105, 105};
const uint8_t REQ_STATUS[]   = {'$', 'M', '<', 0, 101, 101};
const uint8_t REQ_ALTITUDE[] = {'$', 'M', '<', 0, 109, 109};

bool     detectorOn = true;
uint16_t rcAuxRaw   = 0;

bool detectionOn() { return detectorOn; }
bool mspLinkOk()   { return last_us != 0 && micros() - last_us < 200000UL; }

enum ParseState {
  WAIT_DOLLAR, WAIT_M, WAIT_DIR,
  WAIT_SIZE, WAIT_CODE, WAIT_PAYLOAD, WAIT_CRC
};

ParseState pState = WAIT_DOLLAR;
uint8_t    pSize=0, pCode=0, pIdx=0, pCrc=0;
uint8_t    pBuf[32];

float        pkR = 0, pkP = 0, pkY = 0;
unsigned int attSamples = 0;

void processMSPAttitude() {
  int16_t raw_roll  = (int16_t)(pBuf[0] | (pBuf[1] << 8));
  int16_t raw_pitch = (int16_t)(pBuf[2] | (pBuf[3] << 8));
  int16_t raw_yaw   = (int16_t)(pBuf[4] | (pBuf[5] << 8));

  float new_roll  = raw_roll  / 10.0f;  // decidegrees
  float new_pitch = raw_pitch / 10.0f;  // decidegrees (Euler: limited to +/-90)
  float new_yaw   = (float)raw_yaw;  // whole degrees

  unsigned long now_us = micros();
  bool  fresh = false;
  float dt    = 0.0f;

  if (last_us != 0) {
    dt = (now_us - last_us) / 1000000.0f;

    if (dt < MIN_SAMPLE_DT) return;

    if (dt < MAX_SAMPLE_DT) {
      float dR = angleDelta(new_roll,  last_roll);
      float dP = angleDelta(new_pitch, last_pitch);
      float dY = angleDelta(new_yaw,   last_yaw);

      bool nearPole = (fabs(new_pitch) > GIMBAL_ZONE_DEG) || (fabs(last_pitch) > GIMBAL_ZONE_DEG);
      bool fold     = (fabs(dR) > 90.0f) && (fabs(dY) > 90.0f);
      if (nearPole || fold) { dR = 0.0f; dY = 0.0f; }
      if (fold)                         dP = s_pitch * dt;
      else if (fabs(last_roll) > 90.0f) dP = -dP;

      s_roll  = smoothRoll .push(dR, dt);
      s_pitch = smoothPitch.push(dP, dt);
      s_yaw   = smoothYaw  .push(dY, dt);
      fresh   = true;

      attSamples++;
      if (fabs(s_roll)  > pkR) pkR = fabs(s_roll);
      if (fabs(s_pitch) > pkP) pkP = fabs(s_pitch);
      if (fabs(s_yaw)   > pkY) pkY = fabs(s_yaw);
    } else {
      smoothRoll.reset(); smoothPitch.reset(); smoothYaw.reset();
      s_roll = s_pitch = s_yaw = 0.0f;
    }
  }

  roll  = new_roll;  last_roll  = new_roll;
  pitch = new_pitch; last_pitch = new_pitch;
  yaw   = new_yaw;   last_yaw   = new_yaw;
  last_us = now_us;

  if (fresh && detectorOn) updateTrickDetection(millis(), dt);
}

void processMSPRC() {
  for (int i = 0; i < 4 && i * 2 + 1 < (int)pSize && i * 2 + 1 < (int)sizeof(pBuf); i++)
    rcRaw[i] = (uint16_t)(pBuf[i * 2] | (pBuf[i * 2 + 1] << 8));

  int offset = THROTTLE_CH * 2;
  if (offset + 1 < (int)sizeof(pBuf)) {
    uint16_t raw = (uint16_t)(pBuf[offset] | (pBuf[offset + 1] << 8));
    throttle = constrain((float)raw, 1000.0f, 2000.0f);
    rcSeq++;
    rcHistPush(millis(), throttle);
  }
#if ENABLE_SWITCH_CH >= 0
  int ao = ENABLE_SWITCH_CH * 2;
  if (ao + 1 < (int)pSize && ao + 1 < (int)sizeof(pBuf)) {
    rcAuxRaw = (uint16_t)(pBuf[ao] | (pBuf[ao + 1] << 8));
    if (rcAuxRaw >= 900 && rcAuxRaw <= 2100) {
      detectorOn = !(rcAuxRaw >= ENABLE_OFF_MIN && rcAuxRaw <= ENABLE_OFF_MAX);
    }
  }
#endif
}

void processMSPStatus() {
  osdArmed = (pBuf[6] & 0x01) != 0;
}

void processMSPAltitude() {
  int32_t a = (int32_t)((uint32_t)pBuf[0] | ((uint32_t)pBuf[1] << 8) | ((uint32_t)pBuf[2] << 16) | ((uint32_t)pBuf[3] << 24));
  int16_t v = (int16_t)((uint16_t)pBuf[4] | ((uint16_t)pBuf[5] << 8));
  altCmEst  = a;
  varioMps  = (float)v / 100.0f;
  varioAtMs = millis();
  varioSeq++;
}

void parseByte(uint8_t c) {
  switch (pState) {
    case WAIT_DOLLAR: if (c=='$') pState=WAIT_M; break;
    case WAIT_M:      pState=(c=='M')?WAIT_DIR:((c=='$')?WAIT_M:WAIT_DOLLAR); break;
    case WAIT_DIR:    pState=(c=='>')?WAIT_SIZE:WAIT_DOLLAR; break;
    case WAIT_SIZE:   pSize=c; pIdx=0; pCrc=c; pState=WAIT_CODE; break;
    case WAIT_CODE:   pCode=c; pCrc^=c; pState=(pSize>0)?WAIT_PAYLOAD:WAIT_CRC; break;
    case WAIT_PAYLOAD:
      if (pIdx < sizeof(pBuf)) pBuf[pIdx] = c;
      pCrc ^= c;
      if (++pIdx >= pSize) pState=WAIT_CRC;
      break;
    case WAIT_CRC:
      if (c == pCrc) {
        if (pCode == MSP_ATTITUDE && pSize == 6)          processMSPAttitude();
        else if (pCode == MSP_RC && pSize >= (THROTTLE_CH+1)*2) processMSPRC();
        else if (pCode == MSP_STATUS && pSize >= 10)      processMSPStatus();
        else if (pCode == MSP_ALTITUDE && pSize >= 6)     processMSPAltitude();
      }
      pState=WAIT_DOLLAR;
      break;
  }
}

// ---- SETUP ----
void resetAllDetectors() {
  smoothRoll.reset(); smoothPitch.reset(); smoothYaw.reset();
  resetTrick();
  hlReset();
  ffReset(flopFlip);
  ffReset(flipFlop);
  ffReset(lookback);
  splitFlipReset(0);
  hangRollReset(0);
  yawHangReset(0);
  cartwheelReset();  cwStanceSide = 0;  cwStanceMs = 0;  cwBankLatch = 0;  cwWasBanked = false;
  rubiksReset(0);
  streakReset(flipStreak);
  streakReset(rollStreak);
  diveReset();
  rocketReset();
  backReset();  backNearReset();
  vannyReset(0);
  orbReset();
  fig8Reset();
  trippyReset();
  tornadoReset();
  holdReset();
}

void setup() {
  Serial.begin(115200);

#if defined(ARDUINO_ARCH_RP2040) && !defined(ARDUINO_ARCH_MBED)
  FC_SERIAL.setFIFOSize(256);
#endif
  FC_SERIAL.begin(FC_BAUD);

  led.begin(); led.clear(); led.show();
  resetAllDetectors();
  osdBlank(osdBuf);
  osdBlank(osdField);
  delay(500);

  Serial.println(F("============================================"));
  Serial.println(F("  FPV STUNT DETECTOR  v1.0"));
  Serial.println(F("============================================"));
  Serial.println();
#if ENABLE_SWITCH_CH >= 0
#if ENABLE_OFF_MIN >= 1600
  Serial.println(F("Detection switch: AUX3, 2-position (OFF when the switch is high, ON when low)"));
#else
  Serial.println(F("Detection switch: AUX3, 3-position (OFF in the middle position, ON up or down)"));
#endif
#else
  Serial.println(F("Detection switch: none, always on"));
#endif
  Serial.println(F("OSD: centre the CUSTOM MSG1 box on the Configurator's yellow ruler line."));
  Serial.println(F("     Messages 2 + 3: left edges on ruler ticks -16 and 0. Message 4: anywhere."));
  Serial.println(F("     (names longer than the 11-character box start at its left edge)"));
  Serial.println();
  Serial.println(F("\xF0\x9F\x9F\xA1 STARTED  \xF0\x9F\x94\xB4 FAILED  \xF0\x9F\x9F\xA2 COMPLETE"));
  Serial.println();

  osdSendClear();

}

// ---- LOOP ----
unsigned long lastRCReq   = 0;
unsigned long lastStatReq = 0;
unsigned long lastAltReq  = 0;
unsigned long lastPrint   = 0;
static unsigned long nextAttUs = 0;

void mspEnqueueAtt() {
  if (mspAttQueued) return;
  if (mspEnqueueEx(REQ_ATTITUDE, sizeof(REQ_ATTITUDE), true, false)) mspAttQueued = true;
}

void loop() {
  updateLED();
#if ENABLE_SWITCH_CH >= 0
  static bool detWasOn = true;
  if (detectorOn != detWasOn) {
    detWasOn = detectorOn;
    resetAllDetectors();
    osdTrickCount = 0;
    osdBlank(osdBuf);
    Serial.println(detectorOn ? F("[SWITCH] detector ON (state reset)") : F("[SWITCH] detector OFF"));
  }
  if (!detectorOn) {
    static unsigned long offBlankAt = 0;
    if (millis() - offBlankAt >= 500) {
      offBlankAt = millis();
      osdSendClear();
#if OSD_SECONDARY
      osdSendPairText("");
      osdSendFieldIdx(3, "                ");
#endif
    }
  } else
#endif
  {
    updateOSD();
    updateSecondaryOSD();
  }

  unsigned long now   = millis();
  unsigned long nowUs = micros();

  if ((long)(nowUs - nextAttUs) >= 0) {
    nextAttUs += REQUEST_US;
    if ((long)(nowUs - nextAttUs) > (long)REQUEST_US) nextAttUs = nowUs + REQUEST_US;
    mspEnqueueAtt();
  }
  unsigned long rcEvery = (trick.active && trick.category == CAT_FLIP) ? RC_POLL_FLIP_MS : RC_POLL_MS;
  if (now - lastRCReq >= rcEvery) {
    lastRCReq = now;
    mspEnqueue(REQ_RC, sizeof(REQ_RC));
  }
  if (now - lastStatReq >= STATUS_POLL_MS) {
    lastStatReq = now;
    mspEnqueue(REQ_STATUS, sizeof(REQ_STATUS));
  }
  if (now - lastAltReq >= ALT_POLL_MS) {
    lastAltReq = now;
    mspEnqueue(REQ_ALTITUDE, sizeof(REQ_ALTITUDE));
  }

  mspService();

  while (FC_SERIAL.available()) parseByte(FC_SERIAL.read());

  if (now - lastPrint >= 500) {
    lastPrint = now;
    LogBuf lb;
    if (!trick.active) {
      lb.print(mspLinkOk() ? F("[MSP ok] ") : F("[MSP DEAD - no ATTITUDE reply] "));
      lb.print(F("R:")); lb.print(roll, 1);
      lb.print(F(" P:")); lb.print(pitch, 1);
      lb.print(F(" Y:")); lb.print(yaw, 1);
      lb.print(F(" | r:")); lb.print(s_roll, 0);
      lb.print(F(" p:")); lb.print(s_pitch, 0);
      lb.print(F(" y:")); lb.print(s_yaw, 0);
      lb.print(F(" | peak r:")); lb.print(pkR, 0);
      lb.print(F(" p:")); lb.print(pkP, 0);
      lb.print(F(" y:")); lb.print(pkY, 0);
      lb.print(F(" | ")); lb.print(attSamples * 2); lb.print(F("Hz"));
      lb.print(F(" q:")); lb.print(mspQCount);
      lb.print(F(" drop:")); lb.print(mspDropped);
      lb.print(F(" thr:")); lb.print(throttle, 0);
      lb.print(F(" rc:")); lb.print(rcRaw[0]);
      lb.print(F("/")); lb.print(rcRaw[1]);
      lb.print(F("/")); lb.print(rcRaw[2]);
      lb.print(F("/")); lb.print(rcRaw[3]);
      lb.print(osdArmed ? F(" ARMED") : F(" disarm"));
      if (varioFresh(now)) { lb.print(F(" alt:")); lb.print((float)altCmEst / 100.0f, 1); lb.print(F("m vs:")); lb.print(varioMps, 2); }
      else                 lb.print(F(" vs:n/a"));
#if ENABLE_SWITCH_CH >= 0
      lb.print(F(" aux:")); lb.print(rcAuxRaw); lb.print(detectorOn ? F(" DET:on") : F(" DET:OFF"));
#endif
      lb.print(F(" tricks:")); lb.println(osdTrickCount);
    } else {
      lb.print(F("  ["));  lb.print(trickName(trick.type));
      lb.print(F("] "));   lb.print(trick.accumulated, 0); lb.print(F(" deg"));
      if (trick.category == CAT_FLIP) {
        lb.print(F(" / ")); lb.print(FLIP_MIN_DEG, 0);
        lb.print(F("  sustained ")); lb.print(trick.flipSustainedMs, 0); lb.print(F(" ms"));
      }
      lb.print(F("  peak ")); lb.print(trick.peakRate, 0); lb.println(F(" deg/s"));
    }
    lb.out();
    pkR = pkP = pkY = 0;
    attSamples = 0;
  }
}
