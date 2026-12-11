/*
  (c) 2026 blueprint@poetaster.de
  GPLv3

      Some sources, including the stmlib, rings, braids and plaits libs are
      MIT License Copyright (c)  2020 (emilie.o.gillet@gmail.com)
*/

bool debug = true;

#include <Arduino.h>
#include <math.h>
#include "stdio.h"
#include "pico/stdlib.h"
#include "hardware/gpio.h"
#include "hardware/sync.h"
#include <hardware/pwm.h>
#include <EEPROM.h>

#include <iostream>
#include <vector>
#include <algorithm>

// dexed includes midi so we don't need this
//MIDI_CREATE_DEFAULT_INSTANCE();

// start with CV input, switch on midi in or setting.
bool midi_switch = false;
bool midi_switch_setting = false;

#include <I2S.h>
#define SAMPLERATE 24000

#define pBCLK 12 
#define pWS (pBCLK+1)
#define pDOUT 15
I2S DAC(OUTPUT, pBCLK, pDOUT);


// One render block == one I2S buffer == kBlockSize stereo frames.
#define kBlockSize 64   /* must be a multiple of the engine internal block size (_N_ = 64) */

// create GADSR env
#include "GADSR.h"
GADSR *env = new GADSR();
float envAttack;
float envDecay;
int envRelease;
float envSustain;
long envTimer = 0;

#include "picodexed.h"

// utility
// Apply a knob delta to a 0-127 parameter, clamped at both ends.
static uint8_t applyDelta(uint8_t current, int delta)
{
    return (uint8_t)constrain((int)current + delta, 0, 127);
}
double randomDouble( double minf, double maxf) {
  return minf + random(1UL << 31) * (maxf - minf) / (1UL << 31);  // use 1ULL<<63 for max double values)
}

double median(std::vector<int>& numbers) {
  std::sort(numbers.begin(), numbers.end());
  int n = numbers.size();
  return n % 2 == 0 ? (numbers[n / 2 - 1] + numbers[n / 2]) / 2.0 : numbers[n / 2];
}

float mapf(float value, float fromLow, float fromHigh, float toLow, float toHigh) {
  float result;
  result = (value - fromLow) * (toHigh - toLow) / (fromHigh - fromLow) + toLow;
  return result;
}

int cv_avg = 3;
int16_t avg_cv(int cv_in) {

  //std::vector<int> data;
  int16_t val = 0;

  //for (int j = 0; j < cv_avg; ++j) data.push_back(analogRead(cv_in)); // val += analogRead(cv_in); // read the A/D a few times and average for a more stable value
  for (int j = 0; j < cv_avg; ++j) val += analogRead(cv_in); // read the A/D a few times and average for a more stable value
  val = val / cv_avg;

  //return median(data);

  return val;
}

/*
 *  set the globals to values from last saved voice parameters
 */

// calibration global
// we are simply using the mapping_upper_limit set by reading CV1 ADC
// while in calibration mode as the top and dividing by number of notes
// on the niftykeyz, 6 octaves get's us the full range.

bool calibrating = false;
byte octaveTotal = 6;
byte octaveOffset = 0;
float data;
float pitch;
float pitch_offset = 0; // 36 in mmm 10volt input
float freq;
int voltage;
float max_voltage_of_adc = 3.3;
float voltage_division_ratio = 0.3333333333333;
float notes_per_octave = 12;
float volts_per_octave = 0.54;
float mapping_upper_limit = 4095; //60.0f; //(max_voltage_of_adc / voltage_division_ratio) * notes_per_octave * volts_per_octave;
float mapping_lower_limit = 0; //36.0f;

//int mapping_upper_limit = 4095; // raw ADC value at the top of the CV1 range (max 4095)
//int mapping_lower_limit = 0;


// trigger is on gp0

// cv input
#define CV1 (40u)
#define CV2 (43u)
#define CV3 (41u)
#define CV4 (44u)
#define CV5 (42u)
#define CV6 (46u)

int cv_ins[6] = {CV1, CV2, CV3, CV4, CV5, CV6};

// buffer for input to rings exciter
float CV1_buffer[32];

// button inputs
#define SW2 14 //38 // was 34
#define SW3 7 
#define SW1 39
#define SW4 38

#include <Bounce2.h>
Bounce2::Button btn_a = Bounce2::Button();
Bounce2::Button btn_b = Bounce2::Button();
Bounce2::Button btn_meta = Bounce2::Button();
Bounce2::Button btn_c = Bounce2::Button();

int btn_c_state;
int btn_b_state;
int btn_a_state;
int display_mode = 0;

// Generic pin state variable
byte pinState;

// common output buffers
int16_t out_bufferL[32];
int16_t out_bufferR[32];

// sample buffer for clouds
int16_t sample_buffer[32]; // used while we play samples for demo

char voiceName[11]; // use picodexed::GetVoiceName(bufer)

// voice params
int bank_number = 0; // 0 - 34
int program_number = 0;  // 0-31

float global_volume = 0.7;

// Engine setup
#include "picodexed.h"
CPicoDexed picoDexed;

// we are reusing the plaits nomenclature for all modules
// Plaits modulation vars
int8_t lfoShape_in = 0; // IN(4);
int8_t lfoSpeed_in = 32;
int8_t fltCutoff_in = 96;
int8_t fltReso_in = 32;
int8_t modulation_in = 16; //IN(6);
int8_t algo_in; //IN(6);

float lpg_in = 0.2f ;// IN(11);
uint8_t pitch_in = 42;
float trigger_in = 0.0f; //IN(5);
int8_t engine_in; // deprecated
char engine_name; // deprecated
int bpm;

// used for eeprom methods load/save
int16_t selected_preset;
int8_t save_preset;
bool loadSave ;
bool loading;

// persist bytes?
int8_t saved_lfoShape = lfoShape_in;
int8_t saved_lfoSpeed = lfoSpeed_in;
int8_t saved_fltCutoff = fltCutoff_in;
int8_t saved_fltReso = fltReso_in;
int8_t saved_algo = 0;
int8_t saved_modulation = 0;
int8_t saved_level = 1.0f; // deprecated?

// persist global
int8_t fm_mod = 0 ; //IN(7);
int8_t fltCutoff_mod = 0; //IN(8);
int8_t lfoShape_mod = 0; //IN(9);
int8_t lfoSpeed_mod = 0; //IN(9);
int8_t decay_in = 0; // IN(10);
int8_t fltReso_mod = 64;

bool trigger_on = false;

// --- note stack: accumulate up to TRIGGER_MAX_NOTES while the trigger is held ---
#define TRIGGER_MAX_NOTES 8
static uint8_t noteStack[TRIGGER_MAX_NOTES]; // index 0 = oldest, last = newest
static uint8_t noteCount = 0;                // 0..TRIGGER_MAX_NOTES

// Add note; if full, evict & return the oldest or 255 for none
static uint8_t notePush(uint8_t pitch) 
{
  uint8_t evicted = 255;
  if (noteCount >= TRIGGER_MAX_NOTES) {
    evicted = noteStack[0];
    for (uint8_t i = 0; i + 1 < TRIGGER_MAX_NOTES; i++) noteStack[i] = noteStack[i + 1];
  } else {
    noteCount++;
  }
  noteStack[noteCount - 1] = pitch;
  return evicted;
}
static void noteClear(void) { noteCount = 0; }

// True if this pitch is sounding
static bool noteInStack(uint8_t pitch) {
  for (uint8_t i = 0; i < noteCount; i++) if (noteStack[i] == pitch) return true;
  return false;
}

// midi related functions
#include "Midier.h"
//#include "midi.h"

int device_initialized = 0 ; // used to identify if the eeprom has been written.
#include "eeprom.h"

bool writing = false;
bool reading = false;

const int encoderSW_pin = 28;

// encoder related // 2,3 8,9
// define bournes here for the two variants, one with ec11 and one with bournes
//#define BOURNES 1

// ugly, but using both ranges does not work
// this depends on poetasters version of the arduino library
#include "pio_encoder.h"
PioEncoder encA(10);//, PIO pio0); // 9/10 flipped
PioEncoder encB(2);//, PIO pio0);
PioEncoder encC(8);//, PIO pio0);

// PioEncoder encM(6, PIO pio0);
// sadly we need a second approach.

#include <RotaryEncoder.h>
// Setup a RotaryEncoder without pio/ the meta: 36, 37 usually
// bournes is flipped
#if defined(BOURNES)
RotaryEncoder encM( 36,  37,  RotaryEncoder::LatchMode::TWO03); // bournes
#else
RotaryEncoder encM( 36,  37,  RotaryEncoder::LatchMode::TWO03); // mark
#endif

int encC_pos_last = 0;
int encC_delta = 0;
int encA_pos_last = 0;
int encA_delta = 0;
int encB_pos_last = 0;
int encB_delta = 0;
int encM_pos_last = 0;
int encM_delta = 0;


uint32_t encC_push_millis;
uint32_t step_push_millis;
bool encoder_held = false;


// display related
const int oled_sda_pin = 4;
const int oled_scl_pin = 5;
const int oled_i2c_addr = 0x3C;
const int dw = 128;
const int dh = 32;

#include <Adafruit_SSD1306.h>
#define OLED_RESET     -1 // Reset pin # (or -1 if sharing Arduino reset pin)
#define SCREEN_ADDRESS 0x3C ///< See datasheet for Address; 0x3D for 128x64, 0x3C for 128x32
Adafruit_SSD1306 display(dw, dh, &Wire, OLED_RESET);

#include "font.h"
#include "helvnCB6pt7b.h"
#define myfont helvnCB6pt7b // Org_01 looks better but is small.
#define smallfont Org_01
#include "display.h"


// buttons & knobs defines/functions
//#include "control.h"


// audio related defines

int current_track;
int32_t update_timer;
int32_t button_timer;
int update_interval = 30;
int engineCount = 0;
bool button_state = true;

// last time btn_a release
unsigned long btnOneLastTime = 0;
unsigned long btnTwoLastTime = 0;
unsigned long btnFourLastTime = 0;
int32_t previous_pitch = 40;

bool just_booting = true;

//File settingsFile;

// need a wrapper since we must update globals in this scope when loading programs
void loadProgram( uint8_t program ) {

  picoDexed.ProgramChange ( program );
  picoDexed.GetVoiceName( voiceName );
  // reset these to the stored values
  lfoShape_in  = picoDexed.GetLFOWaveform();
  lfoSpeed_in  = picoDexed.GetLFOSpeed();
  algo_in = picoDexed.GetAlgorithm();

}

// check all cv inputs and if none are changing,
// return false 

bool cv_connected(){

  bool connected = false;
  int cvs[6] = {0,0,0,0,0,0};

  // seed cv collection
  for (int j = 1; j < 6; ++j) {
      // collect cv for each input
      cvs[j] = analogRead(cv_ins[j]);
  }

  for (int i = 0; i < 10; i++) {
  // take 10 samples
    for (int j = 1; j < 6; j++) {
      if ( cvs[j] != analogRead(cv_ins[j]) ) {
          return true ;
      }
    }
  }
  return false;
}

void setup() {

  if (debug) {
    Serial.begin(57600);
    Serial.println(F("YUP"));
  }
  // initialize picoDexed to get an initial voice loaded
  picoDexed.Init();
  picoDexed.SetSustain(0); // keep the sustain pedal OFF so keyup() actually releases notes

  // start encoders MUST be first because of PIO init?
  //pio_set_gpio_base(PIO pio1, 16); this fails, do it in begin.
  //pio_set_gpio_base(PIO pio0, 0);
  // the flips here are for bournes encoders
#if defined(BOURNES)
  encC.begin();
  encC.flip(); 
  encA.begin();
  encB.begin();
  encB.flip(); 
#else
  // mark
  encC.begin();
  encA.begin();
  encA.flip(); 
  encB.begin();
#endif

  delay(100);

  // doesn't really get us anything
  analogReadResolution(12);

  // thi is to switch to PWM for power to avoid ripple noise
  pinMode(23, OUTPUT);
  digitalWrite(23, HIGH);

  // mute pin is LOW
  pinMode(47, OUTPUT);
  digitalWrite(47, HIGH);

  // not really useful in the modular
  pinMode(LED_BUILTIN, OUTPUT);

  // CV
  pinMode(CV1, INPUT);
  pinMode(CV2, INPUT);
  pinMode(CV3, INPUT);
  pinMode(CV4, INPUT);
  pinMode(CV5, INPUT);
  pinMode(CV6, INPUT);
  // trigger in
  pinMode(41u, INPUT);

  // DISPLAY
  Wire.setSDA(oled_sda_pin);
  Wire.setSCL(oled_scl_pin);
  Wire.begin();
  // SSD1306 --  or SH1106 in this case
  if (!display.begin(SSD1306_SWITCHCAPVCC, oled_i2c_addr)) {
    //if (!display.begin( oled_i2c_addr)) {
    Serial.println(F("SSD1306 allocation failed"));
    for (;;) ;  // Don't proceed, loop forever
  }

  displaySplash();

  // buttons
// button inputs
// SW2 14 C
// SW3 7  B
// SW1 39 A
// SW4 38 Meta


  btn_meta.attach( SW4 , INPUT_PULLUP);
  btn_meta.interval(5);
  btn_meta.setPressedState(LOW);

  btn_a.attach( SW1 , INPUT_PULLUP);
  btn_a.interval(5);
  btn_a.setPressedState(LOW);

  btn_b.attach( SW3 , INPUT_PULLUP);
  btn_b.interval(5);
  btn_b.setPressedState(LOW);

  btn_c.attach( SW2 , INPUT_PULLUP);
  btn_c.interval(5);
  btn_c.setPressedState(LOW);

  // initialize envelope settings
  envAttack = 0.05f;
  envDecay = 0.3f;
  envRelease = 5;
  envSustain = 0.8f;
  env->setAttackRate(envAttack * SAMPLERATE);  // .01 second
  env->setDecayRate(envDecay * SAMPLERATE);
  env->setReleaseRate(envRelease * SAMPLERATE);
  env->setSustainLevel(envSustain);

  // initialize a mode to play
  //mode = midier::Mode::Ionian;
  //makeScale( roots[scaleRoot], mode);

  // init synth engines

  //initPlaits();
  //initRings();
  //initBraids();

  // Initialize wave switch states
  update_timer = millis();
  button_timer = millis();

  // used to indicated we can fetch saved settings
  just_booting = true;

    EEPROM.begin(2048);
    delay(150);

    loadInit();
    if (device_initialized == 3 ) {
      // only one for now 
      //loadLastPreset(); // sets selected_preset from base eeprom save point
      loadMemorySlots();
    } else {
      // first use of device, so prep it.
      selected_preset = 0;
      currentConfig = defaultSlots[0]; // current config is default 0
      initializeEEPROM(); // first run, get settings into all 8 slots
      //bpm = currentConfig.tempo;
      //internalClock = currentConfig.internalClock;
      writeInit(); // set flag for next boot
    }

  // load a program
  loadProgram(0);
  // just to here it for now
  picoDexed.SetModWheel(16);
  picoDexed.SetVolume(127);
}

// main loop for audio rendering
void loop1() {

  if ( DAC.availableForWrite() >= kBlockSize * 4) {
    if ( ! writing && ! calibrating) {

      static int16_t smp[kBlockSize];
      CPicoDexed::SampleCallback(smp, kBlockSize);     // render mono 
      for (size_t i = 0; i < kBlockSize; i++)
        DAC.write16( (int16_t) smp[i] * 2, (int16_t) smp[i] * 2);
      /*
      if (program_number == 0) {
        updatePlaitsAudio();
        // now apply the envelope
        for (size_t i = 0; i < plaits::kBlockSize; ++i) {
          int16_t sampleL = (int16_t) ( (float) outputPlaits[i].out * env->process() * global_volume) ;
          int16_t sampleR = (int16_t) ( (float) outputPlaits[i].aux * env->process() * global_volume) ;
          //out_bufferL[i] = sample;
          DAC.write( sampleL );
          DAC.write( sampleR );
        }

      } */
    } // end writing
  } // end available for write

}

void setup1() {
  DAC.setBuffers(4, kBlockSize);    // 4 buffers x 64 stereo frames (10.7 ms latency)
  DAC.setFrequency(SAMPLERATE);
  DAC.begin();
}

// second core deals with ui / control rate updates
void loop() {

  if (! writing) { // don't do shit when eeprom is being written1.00
    // we need these on boot so the second loop can catch the startup button.
    btn_a.update();
    btn_b.update();
    btn_c.update();
    btn_meta.update();

    unsigned long now = millis();

    // need faster updates
    read_encoders();
    read_trigger();

    if ( now - update_timer > 2 ) {

      //voct_midi(CV1);
      // only read cvs if at least one has input
      if ( cv_connected() == true) {
        read_cv();
      }

      read_buttons();

      // display updates

      if (btn_b_state == 1 && ! calibrating) {
        displayADSR();
      } else if (calibrating) {
        displayCalibration();
      } else {
        if (display_mode == 0) {
          displayModulation();
        } else if (display_mode == 1) {
          displayFilter();
        } else if (display_mode == 2) {
          displayLoadSaveUpdate();
        }
      }
      update_timer = now;
    }
  }
}

/*
 *  set the globals to values from last saved/retrieved voice parameters
   DEFUNCT? set in eeprom function
 */
void setVoiceParameters(){
    lfoShape_in = saved_lfoShape;
    fltCutoff_in = saved_fltCutoff;
    lfoSpeed_in = saved_lfoSpeed;
    fltReso_in = saved_fltReso;
    algo_in = saved_algo;
    modulation_in = saved_modulation;
}

void read_buttons() {

  bool doublePressMode = false;
  bool longPress = false;
  int oneState = btn_a.read();
  int twoState = btn_b.read();
  int fourState = btn_meta.read();

  // we toggle button three for either position or timber encoder action
  if ( btn_c.pressed() ) {
      btn_c_state = !btn_c_state;
      display_mode++;
      if (display_mode > 1) display_mode = 0;
  }
  // we toggle button two state for either  adsr or normal parameters
  if ( btn_b.pressed() ) {
      btn_b_state = !btn_b_state;
  }
  if ( btn_a.pressed() ) {
    just_booting = false;
  }

  // if button one was held for more than 300 millis go to calibration
  // the just booting doesn't actually play a role here. TO-DO

  if ( btn_a.rose() && ! just_booting ) {
    btnOneLastTime = btn_a.previousDuration();
    if ( btnOneLastTime > 350 ) {
      // toggle calibration
      calibrating = ! calibrating;
      longPress = true;
    } else if (btnOneLastTime < 350 ) {
      btn_a_state = !btn_a_state;
      longPress = false;
    }
  }

  // meta button pressed to cycle through banks
  // on on long hold, save or load
  // the load save belongs in a dedicated function
  if (btn_meta.rose()) 
  {
    if ( btn_meta.previousDuration() > 350 && display_mode == 2)
    {
      if (loadSave == true) 
      {
        // save our last settings on meta button
        updateSlot(); // grab current _in values and place in currentConfig
        updateMemorySlot(selected_preset); // currentConfig to selected save preset n
        // Save to eeprom after mute 
        // send null data for (21ms @ 48kHz)
        writing = true;
        digitalWrite(47, HIGH);
        digitalWrite(47, LOW);

        int16_t sampleL = 0;
        unsigned long now = millis();
        while ( millis() - now < 35) {
         DAC.write(sampleL);
         DAC.write(sampleL);
        }
        delay(21);

        saveToEEPROM(0);
        setVoiceParameters();

        delay(1);
        digitalWrite(47, LOW);
        digitalWrite(47, HIGH);
        writing = false;
      } else if (loadSave == false) {
        loading = true;
        loadFromMemorySlot(selected_preset);
        loading = false;
      }

    } else { //  increment current bank on meta button
      unsigned nBank = (picoDexed.GetCurrentBank () + 1) % picoDexed.GetNumBanks();
      picoDexed.BankSelectLSB( (uint8_t) nBank );
      bank_number = nBank;

      //BankSelectLSB only arms the bank, a ProgramChange loads the voice
      loadProgram ( (uint8_t) picoDexed.GetCurrentProgram() );
    }
  }

  if (!doublePressMode && !longPress) {
    // being tripple shure :)

  }
}

void voct_midi(int cv_in) {
  int val = 0;
  //val = analogRead(cv_in); // read the A/D a few times and average for a more stable value
  for (int j = 0; j < 5; ++j) val += analogRead(cv_in); // read the A/D a few times and average for a more stable value
  val = val / 5;
  if (calibrating && val >= 200) { 
    mapping_upper_limit = val;
  }

  int delta = abs(voltage -val);
  int variance =  4; //mapping_upper_limit / ( (  octaveTotal * 12 )  - 10 );
  //if (debug) Serial.printf("V val=%d last=%d d=%d gate=%d\n", val, voltage, delta, (delta>variance)?1:0);

  if (delta > variance) {
    pitch = map( val, 0, mapping_upper_limit, 24, ( octaveTotal * 12) ); // convert pitch CV data value to a MIDI note number
    voltage = val;
    pitch = pitch+octaveOffset;
    constrain(pitch, 0, 127);
    if (debug) Serial.printf("cv: raw=%d limit=%d note=%d\n", val, mapping_upper_limit, (int)pitch);
  }

  pitch_in = (int)pitch;

  // this is a temporary move to get around clicking on trigger + note cv in
  if (pitch != previous_pitch) {
    previous_pitch = pitch;
    // this is the plaits version

  }
}

// in marvelous, moved to digital pin tx/gp0
void read_trigger() {
  int16_t trig ;
  for (int j = 0; j < 5; ++j) trig += analogRead(CV2); // read the A/D a few times and average for a more stable value
  trig = trig / 5 ;

  if (trig  > 900 && ! trigger_on ) {
    // trigger rising start a new phrase
    // we're collecting notes while trigger is on
    if (debug) Serial.print("trig: "); Serial.println(trig);
    noteClear();
    voct_midi(CV1);
    uint8_t p = pitch_in;
    notePush(p);
    picoDexed.keydown(p, 100);
    trigger_in = 1.0f;
    trigger_on = true;
    //if (millis() - envTimer > 50) {
    envTimer = millis();
    env->gate(true);
    //}
  } else if (trigger_on && trig > 700) {
    // trigger held: accumulate notes 

    picoDexed.SetSustain(0); // keep the sustain pedal OFF so keyup() actually releases notes
    voct_midi(CV1); // pitch_in only changes when CV1 moves > variance
    uint8_t p = pitch_in;
    //if (debug) Serial.printf("H p=%d ins=%d n=%d\n", p, noteInStack(p)?1:0, noteCount);
    if (noteInStack(p)) {
      return; // this pitch is already sounding -> nothing new to add
    }
    uint8_t evicted = notePush(p); // evicts the oldest when at TRIGGER_MAX_NOTES
    picoDexed.keydown(p, 100);
    if (debug) Serial.printf("add: note=%d stack=%d evict=%d\n", p, noteCount, (int)evicted);
    if (evicted != 255) {
      picoDexed.keyup(evicted); // oldest "falls off" -> send note off
    }
    picoDexed.SetSustain(127); // back on after eject
  } else if (trigger_on && trig <= 700){
    // trigger falling: release all accumulated notes
    trigger_in = 0.0f;
    for (uint8_t i = 0; i < noteCount; i++) {
      picoDexed.keyup(noteStack[i]);
    }
    // one-shot alternative: picoDexed.notesOff();
    noteClear();
    picoDexed.SetSustain(0); // back on after eject
    envTimer = 0;
    env->gate(false);
    //}
    trigger_on = false;
  }

}

void read_cv() 
{
  // CV updates
  // braids wants 0 - 32767, plaits 0-1
  uint8_t turn;

  //plaits and rings cv
  int16_t timbre = avg_cv(CV5);
  fltCutoff_mod = timbre >> 6; // bitshift 12 - 6 bits
  if ( fltCutoff_mod > 1 ) {
    turn = fltCutoff_in + fltCutoff_mod;
    picoDexed.SetFilterCutoff( constrain(turn, 0, 127) );
  }
  // remove offset if using the diode clamp
  //fltCutoff_mod = fltCutoff_mod - 0.5;

  //  actually set modwheel, not shape
  int16_t morph = avg_cv(CV3) ;
  lfoShape_mod = morph >> 6;
  if ( lfoShape_mod > 1 ) {
    turn = modulation_in + lfoShape_mod;
    picoDexed.SetModWheel( constrain(turn, 0, 127) );
  }
  //lfoShape_mod = lfoShape_mod - 0.5f;

  // don't remember if this was important
  int16_t harm = avg_cv(CV4) ; // f&d noise floor
  lfoSpeed_mod = harm >> 6;
  if ( lfoSpeed_mod > 1 ) {
    turn = lfoSpeed_in + lfoSpeed_mod;
    picoDexed.SetLFOSpeed( constrain(turn, 0, 127) );
  }
  //lfoSpeed_mod = lfoSpeed_mod - 0.5f;
  //lfoSpeed_mod = mapf (  harm, 5.0f, 4090.0f, 0.00f, 0.60f);

  // don't remember if this was important
  int16_t pos = avg_cv(CV6) ; // f&d noise floor
  fltReso_mod =  pos > 6;
  if ( fltReso_mod > 1 ) {
    turn = fltReso_in + fltReso_mod;
    picoDexed.SetFilterCutoff( constrain(turn, 0, 127) );
  }

  // plaits
  //int16_t lpgColor =  avg_cv(CV5);
  //lpg_in = mapf( (float) lpgColor, 180.0f, 4095.0f, 0.00f, 1.000f);

}

void read_encoders() {

  // encM meta is an exceptoin
  encM.tick();

  // C 
  int encC_pos = encC.getCount() / 4;
  if ( encC_pos != encC_pos_last ) {
    encC_delta = (encC_pos - encC_pos_last) ;
  }
  // encoder C does double duty
  if ( encC_delta) {
    if (calibrating) {
      int turn = encC_delta + octaveTotal;
      constrain(turn, 2, 10);
      octaveTotal = turn;
    }  else if (btn_b_state == 0 && display_mode == 0) {

      uint8_t turn = applyDelta(picoDexed.GetLFOSpeed(), encC_delta);
      if (debug) Serial.print("speed: "); Serial.println(turn);
      picoDexed.SetLFOSpeed(turn);
      lfoSpeed_in = turn;

    } else if (btn_b_state == 0 && display_mode == 1) {

      uint8_t turn = fltReso_in + encC_delta;
      constrain(turn, 0, 127);
      picoDexed.SetFilterResonance(turn);
      if (debug) Serial.print("fr: "); Serial.println(turn);
      fltReso_in = turn;

    } else if ( btn_b_state == 1 ) {
      float turn =  encC_delta  + envRelease;
      constrain(turn, 1, 30);
      envRelease = turn;
      env->setReleaseRate(envRelease * SAMPLERATE);
    }
  }
  encC_delta = 0;
  encC_pos_last = encC_pos;

  // A 
  int encA_pos = encA.getCount() / 4;
  if ( encA_pos != encA_pos_last ) {
    encA_delta = (encA_pos - encA_pos_last) ;
  }
  if (encA_delta) {
    // flipped as above
    if (btn_b_state == 0 && display_mode == 0) {

      uint8_t turn = picoDexed.GetLFOWaveform() + encA_delta;
      turn = turn%5;
      if (debug) Serial.print("form: "); Serial.println(turn);
      picoDexed.SetLFOWaveform(turn);
      lfoShape_in = turn;

    }  else if (btn_b_state == 0 && display_mode == 1) {

      uint8_t turn = fltCutoff_in + encA_delta;
      constrain(turn, 0, 127);
      picoDexed.SetFilterCutoff(turn);
      fltCutoff_in = turn ;
      if (debug) Serial.print("fc: "); Serial.println(turn);

    } else if (btn_b_state == 1 ) {
      float turn = ( encA_delta * 0.01f ) + envDecay;
      constrain(turn, 0.f, 1.0f);
      envDecay = turn;
      env->setDecayRate(envDecay * SAMPLERATE);  // .01 second
    }
  }
  encA_pos_last = encA_pos;
  encA_delta = 0;

  // third encoder, actually second
  int encB_pos = encB.getCount() / 4;
  if ( encB_pos != encB_pos_last ) {
    encB_delta = (encB_pos - encB_pos_last);
  }
  if (encB_delta) {
    if (calibrating) {
      int turn = encB_delta + octaveOffset;
      constrain(turn, 0, 24);
      octaveOffset = turn;
    }  else if (btn_b_state == 0 && display_mode == 0) {

      uint8_t turn = modulation_in + encB_delta;
      constrain(turn, 0, 127);
      modulation_in = turn;
      picoDexed.SetModWheel(turn);

    } else if (btn_b_state == 0 && display_mode == 1) {
      float turn = algo_in + encB_delta;
      constrain(turn, 0, 31);
      algo_in = turn;
      picoDexed.SetAlgorithm(turn);

    } else if (btn_b_state == 1 && display_mode != 2) {
      float turn = ( encB_delta * 0.02f ) + envSustain;
      constrain(turn, 0.f, 1.0f);
      envSustain = turn;
      env->setSustainLevel(envSustain);
    } else if (display_mode == 2) {
      selected_preset = selected_preset + encB_delta;
      constrain(selected_preset, 0, 9);
    }
  }
  encB_pos_last = encB_pos;
  encB_delta = 0;


  // meta encoder turned to cycle through voice engines
  int encM_pos = encM.getPosition();
  if ( encM_pos != encM_pos_last ) {
    if (btn_c_state == 0 && btn_b_state == 0 && display_mode != 2 ) {
      program_number = (int8_t) picoDexed.GetCurrentProgram() + (int8_t)encM.getDirection();
      constrain(program_number, 0, 31);
      picoDexed.BankSelectLSB ( (uint8_t)picoDexed.GetCurrentBank() );
      loadProgram ( (uint8_t)program_number );
    } else if (btn_b_state == 1 && display_mode !=2) {
      float turn = ( (int) encM.getDirection() * 0.08f ) + envAttack;
      constrain(turn, 0.f, 1.0f);
      envAttack = turn;
      env->setAttackRate(envAttack * SAMPLERATE);  // .01 second
    } else if (display_mode == 2) {
      if ( (int8_t)encM.getDirection() > 0 ) {
        loadSave = 0;
      }else{
        loadSave = 1;
      }
    }
  }
  encM_pos_last = encM_pos;
}

void slideTo(float* which, float from, float to) {

  // up or down?
  float increment = 0.0f;
  if (from > to) {
    increment = -0.001f;
  } else {
    increment = 0.001f;
  }

  while (from != to){
    from = from + increment;
    *which = from;
  }

}
