/* EEPROM  mostly from modulove A-RYTH-MATIK
*/
#define EEPROM_START_ADDRESS 30
#define NUM_PRESETS 10
#define CONFIG_SIZE (sizeof(ConfigSlot))
#define LAST_USED_SLOT_ADDRESS (EEPROM_START_ADDRESS + NUM_PRESETS * CONFIG_SIZE)

// we have 1 preset progmem and save altered/new settings to eeprom slots

struct ConfigSlot {
  byte voicep[8];
  byte adsr[4];
  byte cvinit[3];
  int tempo;                      // Tempo for the preset
  bool internalClock;             // Clock source state
  byte globalVolume;              // Global volume
  byte program_number;            // dexed program 0 -31 
  byte bank_number;               // dexed bank 0 - 35
};
  // last used preset / slot > 10 is an eeprom slot
// voicep , adsr, mapping, tempo, clock, vol, prog, bank
const ConfigSlot defaultSlots[NUM_PRESETS] = PROGMEM {
  {{ 127, 127, 127, 127, 127, 127, 0, 0 }, { 13, 77, 5, 204 }, { 255, 0, 10 }, 120, 0 , 168 ,  0 ,  0 },
  {{ 127, 127, 127, 127, 127, 127, 0, 0 }, { 13, 77, 5, 204 }, { 255, 0, 10 }, 120, 0 , 168 ,  2 ,  2 },
  {{ 127, 127, 127, 127, 127, 127, 0, 0 }, { 13, 77, 5, 204 }, { 255, 0, 10 }, 120, 0 , 168 ,  3 ,  3 },
  {{ 127, 127, 127, 127, 127, 127, 0, 0 }, { 13, 77, 5, 204 }, { 255, 0, 10 }, 120, 0 , 168 ,  4 ,  4 },
  {{ 127, 127, 127, 127, 127, 127, 0, 0 }, { 13, 77, 5, 204 }, { 255, 0, 10 }, 120, 0 , 168 ,  5 ,  5 },
  {{ 127, 127, 127, 127, 127, 127, 0, 0 }, { 13, 77, 5, 204 }, { 255, 0, 10 }, 120, 0 , 168 ,  6 ,  6 },
  {{ 127, 127, 127, 127, 127, 127, 0, 0 }, { 13, 77, 5, 204 }, { 255, 0, 10 }, 120, 0 , 168 ,  7 ,  7 },
  {{ 127, 127, 127, 127, 127, 127, 0, 0 }, { 13, 77, 5, 204 }, { 255, 0, 10 }, 120, 0 , 168 ,  8 ,  8 },
  {{ 127, 127, 127, 127, 127, 127, 0, 0 }, { 13, 77, 5, 204 }, { 255, 0, 10 }, 120, 0 , 168 ,  9 ,  9 },
  {{ 127, 127, 127, 127, 127, 127, 0, 0 }, { 13, 77, 5, 204 }, { 255, 0, 10 }, 120, 0 , 168 , 10 , 10 },
};

ConfigSlot memorySlots[NUM_PRESETS], currentConfig;

float eeprom_error = 0.0f;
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

    currentConfig.voicep[0] = saved_lfoShape;
    currentConfig.voicep[1] = saved_lfoSpeed;
    currentConfig.voicep[2] = saved_fltCutoff;
    currentConfig.voicep[3] = saved_fltReso;
    currentConfig.voicep[4] = saved_algo;
    currentConfig.voicep[5] = saved_modulation;

    // cv calibration
    currentConfig.cvinit[0] = (byte) map(mapping_upper_limit, 0,4095, 0, 255);
    currentConfig.cvinit[1] = octaveOffset;
    currentConfig.cvinit[2] = octaveTotal;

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
    saved_lfoShape currentConfig.voicep[0];
    saved_lfoSpeed  = currentConfig.voicep[1];
    saved_fltCutoff = currentConfig.voicep[2];
    saved_fltReso = currentConfig.voicep[3];
    saved_algo = Config.voicep[4];
    saved_modulaltion = currentConfig.voicep[5] ;

    // set globals from current voice parameters
    setVoiceParameters();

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
  EEPROM.write(baseAddress, 3);
  if (EEPROM.commit()) {
    if (debug) Serial.println("EEPROM wrote preset");
  } else {
    eeprom_error = 1.2;
    if (debug) Serial.println("ERROR! EEPROM commit failed");
  }
}

void saveToEEPROM(int slot) {
  int baseAddress = EEPROM_START_ADDRESS + (slot * CONFIG_SIZE);
  if (baseAddress + CONFIG_SIZE <= EEPROM.length()) {
    // first update from running values
    updateSlot();
    currentConfig.tempo = bpm;
    //currentConfig.internalClock = internalClock;
    currentConfig.program_number = program_number;
    currentConfig.bank_number = bank_number;
    EEPROM.put(baseAddress, currentConfig);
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
  //ConfigSlot conf;
  // only using voicep for now
  currentConfig = defaultSlots[0];
  memorySlots[0] = defaultSlots[0];
  saveToEEPROM(0);
  /*
  for (uint8_t slot = 0; slot < 8; slot++) {
    currentConfig = defaultSlots[slot];
    memorySlots[slot] = defaultSlots[slot];
    saveToEEPROM(slot);
  }
  */

}

/*
   On device start we read all eeprom slots to be able to access them without recourse to eeprom
*/
void loadMemorySlots() {
  // only one
  int slot = 0;

  //for (uint8_t slot = 0; slot < 8; slot++) {
    int baseAddress = EEPROM_START_ADDRESS + (slot * CONFIG_SIZE);

    if (baseAddress + CONFIG_SIZE <= EEPROM.length()) {
      EEPROM.get(baseAddress, currentConfig);
      memorySlots[0] = currentConfig;
        updateValues();
    } else {
      // Handle the error
      eeprom_error = 3.0;
      if (debug ) Serial.println("EEPROM load Error");
      return;
    }
  //}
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
  if (preset >= sizeof(memorySlots) / sizeof(ConfigSlot)) preset = 0;
  //loadMemoryConfig(&currentConfig, preset);
  currentConfig = memorySlots[preset];
  bpm = currentConfig.tempo;
  program_number = preset;
  internalClock = currentConfig.internalClock;
  // now load them
  updateValues();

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
