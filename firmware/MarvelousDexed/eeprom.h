/* EEPROM  mostly from modulove A-RYTH-MATIK
*/
#define EEPROM_START_ADDRESS 30
#define NUM_PRESETS 10
#define CONFIG_SIZE (sizeof(ConfigSlot))
#define LAST_USED_SLOT_ADDRESS (EEPROM_START_ADDRESS + NUM_PRESETS * CONFIG_SIZE)

// we have 1 preset progmem and save altered/new settings to eeprom slots

struct ConfigSlot {
  byte voicep[6];
  byte adsr[4];
  byte cvinit[3];
  int tempo;                      // Tempo for the preset
  bool internalClock;             // Clock source state
  byte globalVolume;              // Global volume
  byte program_number;            // dexed program 0 -31 
  byte bank_number;               // dexed bank 0 - 35
  byte last_selected;              // last preset used while saving
};
  // last used preset / slot > 10 is an eeprom slot
// voicep , adsr, mapping, tempo, clock, vol, prog, bank
const ConfigSlot defaultSlots[NUM_PRESETS] = PROGMEM {
  {{ 0,   0, 96,  64,   0,  16 }, { 13, 77, 5, 204 }, { 255, 0, 10 }, 120, 0, 168,  0,  0, 0 },
  {{ 1,   8, 96,  64,   0,  17 }, { 13, 77, 5, 204 }, { 255, 0, 10 }, 120, 0, 168,  2,  2, 0 },
  {{ 2,  16, 127, 64,   0,  17 }, { 13, 77, 5, 204 }, { 255, 0, 10 }, 120, 0, 168,  3,  3, 0 },
  {{ 3,  32, 127, 64,   0,  17 }, { 13, 77, 5, 204 }, { 255, 0, 10 }, 120, 0, 168,  4,  4, 0 },
  {{ 0,  64, 64,  64,  16,  17 }, { 13, 77, 5, 204 }, { 255, 0, 10 }, 120, 0, 168,  5,  5, 0 },
  {{ 0,  96, 64,  64,  12,  17 }, { 13, 77, 5, 204 }, { 255, 0, 10 }, 120, 0, 168,  6,  6, 0 },
  {{ 0, 127, 127, 64,  21,  17 }, { 13, 77, 5, 204 }, { 255, 0, 10 }, 120, 0, 168,  7,  7, 0 },
  {{ 3,   0, 127, 32,  24,  17 }, { 13, 77, 5, 204 }, { 255, 0, 10 }, 120, 0, 168,  8,  8, 0 },
  {{ 4,   0, 127, 32,  30,  17 }, { 13, 77, 5, 204 }, { 255, 0, 10 }, 120, 0, 168,  9,  9, 0 },
  {{ 5,   0, 127, 32,   0,  17 }, { 13, 77, 5, 204 }, { 255, 0, 10 }, 120, 0, 168, 10, 10, 0 },
};

ConfigSlot memorySlots[NUM_PRESETS], currentConfig;

float eeprom_error = 0.0f; // why is this a float?
uint8_t internalClock = 0;
bool offset_buf[8][16];  //offset buffer , Stores the offset result

// program_number = (program_number + increment + sizeof(defaultSlots) / sizeof(ConfigSlot)) % (sizeof(defaultSlots) / sizeof(ConfigSlot));

/* persist global
    program_number = saved_prog;
    bank_number = saved_bank;

    lfoShape_in = saved_lfoShape;
    fltCutoff_in = saved_fltCutoff;
    lfoSpeed_in = saved_lfoSpeed;
    fltReso_in = saved_fltReso;
    algo_in = saved_algo;
    modulation_in = saved_modulation;
*/

uint8_t floatToU8(float value) {
    // Clamp the value to [0, 1] to ensure it's within the normalized range
    value = std::clamp(value, 0.0f, 1.0f);
    // Scale and round to the nearest integer in the [0, 255] range
    return static_cast<uint8_t>(std::round(value * 255.00f));
}
float u8ToFloat(uint8_t value) {
    return static_cast<float>(value / 255.0f);
}

void updateSlot() {
    // globals

    currentConfig.bank_number = bank_number;
    currentConfig.program_number = program_number;
    currentConfig.globalVolume = floatToU8(global_volume); 

    // adsr
    currentConfig.adsr[0] = floatToU8(envAttack);
    currentConfig.adsr[1] = floatToU8(envDecay );
    currentConfig.adsr[2] = envRelease;
    currentConfig.adsr[3] = floatToU8(envSustain );

    currentConfig.voicep[0] = lfoShape_in;
    currentConfig.voicep[1] = lfoSpeed_in;
    currentConfig.voicep[2] = fltCutoff_in;
    currentConfig.voicep[3] = fltReso_in;
    currentConfig.voicep[4] = algo_in;
    currentConfig.voicep[5] = modulation_in;

    // cv calibration
    currentConfig.cvinit[0] = (byte) map(mapping_upper_limit, 0,4095, 0, 255);
    currentConfig.cvinit[1] = octaveOffset;
    currentConfig.cvinit[2] = octaveTotal;
    currentConfig.last_selected = selected_preset;

}

void updateValues(){

    bank_number = currentConfig.bank_number;
    program_number = currentConfig.program_number;
    global_volume = u8ToFloat(currentConfig.globalVolume);

    // cv calibration
    mapping_upper_limit =  map(currentConfig.cvinit[0], 0, 255, 0, 4095)  ;
    octaveOffset = currentConfig.cvinit[1] ;
    octaveTotal = currentConfig.cvinit[2] ;

    // adsr
    envAttack = u8ToFloat(currentConfig.adsr[0]);
    envDecay = u8ToFloat(currentConfig.adsr[1]);
    envRelease = currentConfig.adsr[2];
    envSustain = u8ToFloat(currentConfig.adsr[3]);

    env->setAttackRate(envAttack * SAMPLERATE);
    env->setDecayRate(envDecay * SAMPLERATE);
    env->setReleaseRate(envRelease * SAMPLERATE);
    env->setSustainLevel(envSustain);

    // voices
    lfoShape_in = currentConfig.voicep[0];
    lfoSpeed_in  = currentConfig.voicep[1];
    fltCutoff_in = currentConfig.voicep[2];
    fltReso_in = currentConfig.voicep[3];
    algo_in = currentConfig.voicep[4];
    modulation_in = currentConfig.voicep[5] ;

    // set globals from current voice parameters
    //setVoiceParameters();

}

// forward decl - defined in MarvelousDexed.ino
void loadProgram(uint8_t program);

/*
 * push the current config (voice + parameters) to the dexed engine.
 * loadProgram() issues the ProgramChange and reads the voice defaults back
 * into the _in globals, then the saved values overwrite the engine.
 */
void applyPresetToEngine() {

  picoDexed.BankSelectLSB ( (uint8_t) bank_number );
  loadProgram( (uint8_t) program_number);
  picoDexed.SetLFOWaveform((uint8_t) lfoShape_in);
  picoDexed.SetLFOSpeed((uint8_t) lfoSpeed_in);
  picoDexed.SetFilterCutoff((uint8_t) fltCutoff_in);
  picoDexed.SetFilterResonance((uint8_t) fltReso_in);
  picoDexed.SetAlgorithm((uint8_t) algo_in);
  picoDexed.SetModWheel((uint8_t) modulation_in);
}


void loadLastPreset() {
  uint8_t baseAddress = 30;
  program_number = EEPROM.read(baseAddress);
  if (debug) Serial.print("Last preset: ");
  if (debug) Serial.println(program_number);
}

/* loadInit is a function to retrieve the init digit
 * which indicates the device has initialized once
 */
void loadInit() {
  uint8_t baseAddress = 20;
  device_initialized = EEPROM.read(baseAddress);
  if (debug) Serial.print("Last preset: ");
  if (debug) Serial.println(program_number);
}

/* writeInit is a function to set the init digit
 * which indicates the device has initialized once
 */
void writeInit() {
  uint8_t baseAddress = 20;
  EEPROM.write(baseAddress, 9);
  if (EEPROM.commit()) {
    if (debug) Serial.println("EEPROM wrote preset");
  } else {
    eeprom_error = 1.2;
    if (debug) Serial.println("ERROR! EEPROM commit failed");
  }
}

void saveToEEPROM(int slot) {
  if (slot < 0 || slot >= NUM_PRESETS) slot = 0;
  int baseAddress = EEPROM_START_ADDRESS + (slot * CONFIG_SIZE);
  if (baseAddress + CONFIG_SIZE <= EEPROM.length()) {
    // first update from running values
    updateSlot();
    currentConfig.tempo = bpm;
    //currentConfig.internalClock = internalClock;
    currentConfig.program_number = program_number;
    currentConfig.bank_number = bank_number;
    EEPROM.put(baseAddress, currentConfig);
    memorySlots[slot] = currentConfig; // keep the RAM mirror in sync
  } else {
    // Handle error
    eeprom_error = 2.0;
    if (debug ) Serial.println("EEPROM Save Error");
    return;
  }
  if (EEPROM.commit()) {
    if (debug) Serial.println("EEPROM successfully committed");
  } else {
    eeprom_error = 1.3;
    if (debug) Serial.println("ERROR! EEPROM commit failed");
  }

}

/*
   This function takes the default progmem configs and copies them to eeprom
   Thereafter, we can read all eeprom settings at start to reduce noise on loading
*/
void initializeEEPROM() {
  // write every factory-default slot to eeprom and the RAM mirror.
  // (bypasses saveToEEPROM/updateSlot, which would clobber the per-slot
  //  voicep values with the running globals)
  for (int slot = 0; slot < NUM_PRESETS; slot++) {
    memorySlots[slot] = defaultSlots[slot];
    EEPROM.put(EEPROM_START_ADDRESS + (slot * CONFIG_SIZE), memorySlots[slot]);
  }
  EEPROM.commit();
  currentConfig = memorySlots[0];
  if (debug) Serial.println("Initialized EEPROM with factory defaults");
}

/*
   On device start we read all eeprom slots to be able to access them without recourse to eeprom
*/
void loadMemorySlots() 
{
  for (int slot = 0; slot < NUM_PRESETS; slot++) {
    int baseAddress = EEPROM_START_ADDRESS + (slot * CONFIG_SIZE);

    if (baseAddress + CONFIG_SIZE <= EEPROM.length()) {
      EEPROM.get(baseAddress, memorySlots[slot]);
      // reject obviously corrupt slots (older firmware only ever wrote slot 0)
      if (memorySlots[slot].program_number > 31 || memorySlots[slot].bank_number > 35) {
        memorySlots[slot] = defaultSlots[slot];
      }
    } else {
      // Handle the error
      eeprom_error = 3.0;
      if (debug ) Serial.println("EEPROM load Error");
      return;
    }
  }
  // slot 0 is the boot baseline; restore the last-used preset index
  currentConfig = memorySlots[0];
  selected_preset = constrain(memorySlots[0].last_selected, 0, NUM_PRESETS - 1);
  if (debug) Serial.println("Restored selected_preset: " + String(selected_preset));
  updateValues();
}

/* 
 * unused
*/

void loadDefaultConfig(ConfigSlot *config, int index) 
{
// Loading ConfigSlot from PROGMEM
  if (index >= NUM_PRESETS) index = 0;
  memcpy_P(config, &defaultSlots[index], sizeof(ConfigSlot));

}

void loadFromPreset(int preset) 
{
  if (preset >= sizeof(defaultSlots) / sizeof(ConfigSlot)) preset = 0;
  loadDefaultConfig(&currentConfig, preset);
  bpm = currentConfig.tempo;
  internalClock = currentConfig.internalClock;
  if (debug) Serial.println(bpm);
  program_number = preset;
}

// Loading ConfigSlot from memorySlots
void loadMemoryConfig(ConfigSlot *config, int index) 
{
  if (index >= NUM_PRESETS) index = 0;
  memcpy(config, &memorySlots[index], sizeof(ConfigSlot));
}

void loadFromMemorySlot(int preset) 
{
  preset = constrain(preset, 0, NUM_PRESETS - 1);
  currentConfig = memorySlots[preset];
  bpm = currentConfig.tempo;
  program_number = currentConfig.program_number;
  bank_number = currentConfig.bank_number;
  //internalClock = currentConfig.internalClock;
  // now load them
  updateValues();
  applyPresetToEngine(); // and push voice + params to the engine

}

void loadMemorySlotDefaults() 
{
  for (uint8_t i = 0; i < 8; i++) {
    //memorySlots[i] = defaultSlots[i];
    memcpy_P(&memorySlots[i], &defaultSlots[i], sizeof(ConfigSlot));
    if (debug) Serial.println(memorySlots[i].tempo);
  }
}
/*
   On save, update memorySlots
*/
void updateMemorySlot(int preset) {
  if (preset < 0 || preset >= NUM_PRESETS) preset = 0;
  memorySlots[preset] = currentConfig;
}

void loadFromEEPROM(int slot) {
  int baseAddress = EEPROM_START_ADDRESS + (slot * CONFIG_SIZE);
  if (baseAddress + CONFIG_SIZE <= EEPROM.length()) {
    EEPROM.get(baseAddress, currentConfig);
    bpm = currentConfig.tempo;
    internalClock = currentConfig.internalClock;
    //program_number = currentConfig.program_number;
    if (debug) Serial.println(bpm);
    //period = 60000 / bpm / 4;  // Update period with loaded tempo
    //setup_complete = true;
    updateValues(); // and load to memory

  } else {
    // Handle the error
    if (debug ) Serial.println("EEPROM Load Error");
    return;
  }
}

// not used?
void initializeCurrentConfig(bool loadDefaults = false) {
  if (loadDefaults) {
    // Load default configuration from PROGMEM
    memcpy(&currentConfig, &defaultSlots[0], sizeof(ConfigSlot));  // Load the first default slot as the initial configuration
  } else {
    // Load configuration from EEPROM
    int baseAddress = EEPROM_START_ADDRESS;  // Start address for the first slot
    EEPROM.get(baseAddress, currentConfig);
    bpm = currentConfig.tempo;                     // Load tempo
    internalClock = currentConfig.internalClock;     // Load clock state
    program_number = currentConfig.program_number;  // Load last used preset
    if (program_number < NUM_PRESETS) {             // we use overflow to determine if we're in eeprom
      loadFromPreset(program_number);
    } else {
      loadFromEEPROM(1);
    }
  }
}
