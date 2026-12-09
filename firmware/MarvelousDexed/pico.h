// reference for methods exposed by picodexed 
// and used in marvelousMI via midi
/*
 *
In short:
lfo waveshape
lfo speed
modulation depth

filter cutoff
filter resonance
master tune

algorythm
pitchbend/cv

GetVoiceName(char* buffer)

// Take voice name from current loaded voice parameters.
char sVoiceName[VOICE_NAME_SIZE+1]; 
memcpy(sVoiceName, &m_voice[VOICE_NAME], VOICE_NAME_SIZE);
sVoiceName[VOICE_NAME_SIZE] = 0;

char sNumbers[10];
memset(sNumbers,0,10);
sprintf(sNumbers, "%d:%2d", m_nCurrentBank, m_nCurrentVoice);

m_Display.PrintDual(sNumbers, sVoiceName);
//printf("Setting voice: %d (%d) %s\n", m_nCurrentVoice, m_nCurrentBank, sVoiceName);
m_bDisplayChanged = true;



//From cv
    if(cv_changed(1, &v)) picoDexed.SetFilterCutoff    ((uint8_t)((v * 127u) / 4095u));
    if(cv_changed(2, &v)) picoDexed.SetFilterResonance ((uint8_t)((v * 127u) / 4095u));
    if(cv_changed(3, &v)) picoDexed.SetLFOSpeed        ((uint8_t)((v * 99u)  / 4095u));


//From knobs ProcessAdditionalKnobs(CPicoDexed &synth)
// button toggles
synth.SetSustain(s_sus ? 100 : 0);
synth.setPortamentoMode(s_portMode ? 1 : 0);

// encoders
// Apply a knob delta to a 0-127 parameter, clamped at both ends.
static uint8_t applyDelta(uint8_t current, int delta)
{
    return (uint8_t)std::clamp((int)current + delta, 0, 127);
}

synth.SetMasterTune(applyDelta(synth.GetMasterTune(), d));
synth.SetFilterCutoff(applyDelta(synth.GetFilterCutoff(), d));
synth.SetFilterResonance(applyDelta(synth.GetFilterResonance(), d));




//from midi device 
//current voice
int8_t nProgram = (int8_t)m_pSynth->GetCurrentProgram () + nStep;
nProgram = m_pSynth->GetNumVoices () - 1;
//this is from midi which we can probably neglect
m_pSynth->BankSelectLSB ((uint8_t)m_pSynth->GetCurrentBank ());
m_pSynth->ProgramChange ((uint8_t)nProgram);

//current bank
unsigned nBank = (m_pSynth->GetCurrentBank () + 1) % m_pSynth->GetNumBanks();
m_pSynth->BankSelectLSB((uint8_t)nBank);

//BankSelectLSB only arms the bank, a ProgramChange loads the voice
m_pSynth->ProgramChange ( (uint8_t) m_pSynth->GetCurrentProgram() );


The drop through for all cc messages

    else if (m_Message.channel == m_ucChannel || m_ucChannel == MIDIOmni)
    {
        switch (m_Message.type)
        {
            case NoteOn:
                if (m_Message.d2 == 0)
                {
                    // Process as NoteOff
                    m_pSynth->keyup (m_Message.d1);
                }
                else
                {
                    // NoteOn
                    m_pSynth->keydown (m_Message.d1, m_Message.d2);
                }
                break;

            case NoteOff:
                m_pSynth->keyup (m_Message.d1);
                break;

            case AfterTouchChannel:
                m_pSynth->SetAfterTouch(m_Message.d1);
                break;

            case ControlChange:
                switch (m_Message.d1)
                {
                    case 0: // BANKSEL (MSB)
                        m_pSynth->BankSelectMSB(m_Message.d2);
                        break;
                    case 1: // Modulation Wheel
                        m_pSynth->SetModWheel(m_Message.d2);
                        break;

                    case 2: // Breath Controller
                        m_pSynth->SetBreathControl(m_Message.d2);
                        break;
                    case 4: // Foot pedal
                        m_pSynth->SetFootControl(m_Message.d2);
                        break;
                    case 7: // Volume
                        m_pSynth->SetVolume(m_Message.d2);
                        break;
                    case 32: // BANKSEL (LSB)
                        m_pSynth->BankSelectLSB(m_Message.d2);
                        break;

                    case 64: // Sustain
                        m_pSynth->SetSustain(m_Message.d2);
                        break;
                    case 65: // Portamento
                        m_pSynth->SetPortamento(m_Message.d2);
                        break;
                    case 95: // Detune
                        m_pSynth->SetMasterTune(m_Message.d2);
                        break;
                    case 120: // All Sounds Off
                        m_pSynth->panic ();
                        break;
                    case 123: // All Notes Off
                        // As per "MIDI 1.0 Detailed Specification" v4.2
                        // From "ALL NOTES OFF" states:
                        // "Receivers should ignore an All Notes Off message while Omni is on (Modes 1 & 2)"
                        if (m_ucChannel != MIDIOmni)
                        {
                            m_pSynth->notesOff ();
                        }
                        break;
                    case 126: // Poly On
                        if (m_Message.d2 == 0)
                        {
                            m_pSynth->SetMonoMode(false);
                        }
                        break;
                    case 127: // Mono On
                        if (m_Message.d2 == 1)
                        {
                            m_pSynth->SetMonoMode(true);
                        }
                        break;
                    // Minilab 3 rotary encoders
                    // 
                    // in hex 72 is the general encoder 42 right or 3F left
                    // in hex 73 is the general encoder button 7F on, 00 off
                    case 17: // Slider 4 → Volume
                        m_pSynth->SetVolume(m_Message.d2);
                        break;

                    case 18: // Enc 6 → Breath
                        m_pSynth->SetBreathControl(m_Message.d2);
                        break;

                    case 71: // Enc 2 → LFO Waveform
                        m_pSynth->SetLFOWaveform(m_Message.d2);
                        break;

                    case 74: // Enc 1 → LFO Speed
                        m_pSynth->SetLFOSpeed(m_Message.d2);
                        break;

                    case 76: // Enc 3 → FM algorithm (full 0-127 range maps to 32 algorithms)
                        m_pSynth->SetAlgorithm(m_Message.d2);
                        break;

                    // Minilab 3 sliders
                    case 82: // Slider 1 → Filter Cutoff
                        m_pSynth->SetFilterCutoff(m_Message.d2);
                        break;

                    case 83: // Slider 2 → Filter Resonance
                        m_pSynth->SetFilterResonance(m_Message.d2);
                        break;

                    case 85: // Slider 3 → Master Tune
                        m_pSynth->SetMasterTune(m_Message.d2);
                        break;

                    case 114: // General encoder → Program (step up/down per detent)
                        MiniLabProgram (m_Message.d2);
                        break;

                    case 115: // General encoder button → next bank (on press)
                        if (m_Message.d2 >= 64) // 0x7F pressed, 0x00 released
                        {
                            MiniLabBank ();
                        }
                        break;

                    default:
                        // Unsupported
                        break;
                }
                break;
        case ProgramChange:
            m_pSynth->ProgramChange(m_Message.d1);
            break;

        case PitchBend:
            m_pSynth->SetPitchBend(m_Message.d1, m_Message.d2);
            break;

        default:
            break;
        }
        // Finished with this message now
        m_Message.processed = true;
    }
    else
    {
        // m_ucChannel == MIDIDisabled
    }
}
*/

