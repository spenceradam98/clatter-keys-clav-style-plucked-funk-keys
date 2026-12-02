#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "Presets.h"

using namespace juce;

namespace ck
{
namespace
{
String formatValue (const ParamDef& d, float v)
{
    const String unit (d.unit);
    if (unit == "dB") return (v > 0 ? "+" : "") + String (v, 1) + " dB";
    if (unit == "ms") return v < 10 ? String (v, 1) + " ms" : String (roundToInt (v)) + " ms";
    if (unit == "s") return String (v, v < 10 ? 2 : 1) + " s";
    if (unit == "ct") return (v > 0 ? "+" : "") + String (roundToInt (v)) + " ct";
    if (unit == "curve")
    {
        if (std::abs (v) < 0.03f) return "Linear";
        return (v > 0 ? "Hard " : "Soft ") + String (roundToInt (std::abs (v) * 100)) + "%";
    }
    return String (roundToInt (v * 100.0f)) + "%";
}
const Identifier idState ("ClatterKeys"), idTheme ("theme"), idScale ("scale"), idPreset ("preset"), idProgram ("program");
const char* kPresetTag = "ClatterKeysPreset";
const char* kPresetExt = ".ckpreset";
} // namespace

AudioProcessorValueTreeState::ParameterLayout ClatterKeysProcessor::createLayout()
{
    std::vector<std::unique_ptr<RangedAudioParameter>> p;
    const auto* defs = paramDefs();
    for (int i = 0; i < NumParams; ++i)
    {
        const auto& d = defs[i];
        const ParameterID pid { d.id, 1 };
        switch (d.kind)
        {
            case Kind::Bool:
                p.push_back (std::make_unique<AudioParameterBool> (pid, d.name, d.def > 0.5f));
                break;
            case Kind::Choice:
                p.push_back (std::make_unique<AudioParameterChoice> (pid, d.name, StringArray::fromTokens (d.choices, "|", ""), (int) d.def));
                break;
            case Kind::Int:
            {
                const String unit (d.unit);
                auto attrs = AudioParameterIntAttributes().withStringFromValueFunction ([unit] (int v, int)
                {
                    if (unit == "st") return String (v) + " st";
                    if (unit == "voices") return String (v) + " voices";
                    return String (v);
                });
                p.push_back (std::make_unique<AudioParameterInt> (pid, d.name, (int) d.min, (int) d.max, (int) d.def, attrs));
                break;
            }
            case Kind::Float:
            default:
            {
                NormalisableRange<float> range (d.min, d.max);
                if (d.centre > d.min && d.centre < d.max) range.setSkewForCentre (d.centre);
                const String unit (d.unit);
                const auto attrs = AudioParameterFloatAttributes()
                                       .withLabel (unit == "dB" || unit == "ms" || unit == "s" ? unit : String())
                                       .withStringFromValueFunction ([d] (float v, int) { return formatValue (d, v); });
                p.push_back (std::make_unique<AudioParameterFloat> (pid, d.name, range, d.def, attrs));
                break;
            }
        }
    }
    return { p.begin(), p.end() };
}

ClatterKeysProcessor::ClatterKeysProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "ClatterKeys", createLayout())
{
    const auto* defs = paramDefs();
    for (int i = 0; i < NumParams; ++i) raw[(size_t) i] = apvts.getRawParameterValue (defs[i].id);
    events.reserve (1024);
}

bool ClatterKeysProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == AudioChannelSet::mono() || out == AudioChannelSet::stereo();
}

void ClatterKeysProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    for (int i = 0; i < NumParams; ++i) engine.setParam (i, raw[(size_t) i]->load());
    engine.prepare (sampleRate, samplesPerBlock);
    keyboardState.reset();
}

void ClatterKeysProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer& midi)
{
    ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    if (n == 0 || buffer.getNumChannels() == 0) return;

    keyboardState.processNextMidiBuffer (midi, 0, n, true);
    for (int i = 0; i < NumParams; ++i) engine.setParam (i, raw[(size_t) i]->load());

    events.clear();
    for (const auto meta : midi)
    {
        const auto m = meta.getMessage();
        MidiEvent e; e.offset = jlimit (0, n - 1, meta.samplePosition);
        if (m.isNoteOn()) { e.type = MidiEvent::NoteOn; e.note = m.getNoteNumber(); e.value = m.getFloatVelocity(); }
        else if (m.isNoteOff()) { e.type = MidiEvent::NoteOff; e.note = m.getNoteNumber(); }
        else if (m.isPitchWheel()) { e.type = MidiEvent::Bend; e.value = (float) (m.getPitchWheelValue() - 8192) / 8192.0f; }
        else if (m.isControllerOfType (1)) { e.type = MidiEvent::ModWheel; e.value = (float) m.getControllerValue() / 127.0f; }
        else if (m.isSustainPedalOn() || m.isSustainPedalOff()) { e.type = MidiEvent::Sustain; e.value = m.isSustainPedalOn() ? 1.0f : 0.0f; }
        else if (m.isAllNotesOff() || m.isAllSoundOff()) e.type = MidiEvent::AllOff;
        else continue;
        if (events.size() < events.capacity()) events.push_back (e);
    }
    midi.clear();

    float* l = buffer.getWritePointer (0);
    float* r = buffer.getNumChannels() > 1 ? buffer.getWritePointer (1) : nullptr;
    engine.process (l, r, n, events.data(), (int) events.size());
    for (int c = 2; c < buffer.getNumChannels(); ++c) buffer.copyFrom (c, 0, buffer, 0, 0, n);
}

AudioProcessorEditor* ClatterKeysProcessor::createEditor() { return new ClatterKeysEditor (*this); }

// ---- presets -------------------------------------------------------------------------------

int ClatterKeysProcessor::getNumPrograms() { return (int) factoryPresets().size(); }

const String ClatterKeysProcessor::getProgramName (int index)
{
    const auto& f = factoryPresets();
    return isPositiveAndBelow (index, (int) f.size()) ? String (f[(size_t) index].name) : String();
}

void ClatterKeysProcessor::applyValues (const std::array<float, NumParams>& v)
{
    const auto* defs = paramDefs();
    for (int i = 0; i < NumParams; ++i)
        if (auto* p = apvts.getParameter (defs[i].id))
            p->setValueNotifyingHost (p->convertTo0to1 (v[(size_t) i]));
}

void ClatterKeysProcessor::loadFactoryPreset (int index)
{
    const auto& f = factoryPresets();
    if (! isPositiveAndBelow (index, (int) f.size())) return;
    applyValues (f[(size_t) index].values);
    currentProgram = index;
    presetName = f[(size_t) index].name;
}

File ClatterKeysProcessor::userPresetFolder()
{
    return File::getSpecialLocation (File::userApplicationDataDirectory)
#if JUCE_MAC
        .getChildFile ("Application Support")
#endif
        .getChildFile ("Clatter Keys").getChildFile ("Presets");
}

Array<File> ClatterKeysProcessor::userPresets() const
{
    auto files = userPresetFolder().findChildFiles (File::findFiles, false, String ("*") + kPresetExt);
    files.sort();
    return files;
}

bool ClatterKeysProcessor::saveUserPreset (const String& name)
{
    const auto clean = File::createLegalFileName (name.trim());
    if (clean.isEmpty()) return false;
    auto folder = userPresetFolder();
    if (! folder.createDirectory()) return false;
    ValueTree t (kPresetTag);
    t.setProperty ("name", clean, nullptr);
    const auto* defs = paramDefs();
    for (int i = 0; i < NumParams; ++i) t.setProperty (defs[i].id, raw[(size_t) i]->load(), nullptr);
    auto xml = t.createXml();
    if (xml == nullptr || ! xml->writeTo (folder.getChildFile (clean + kPresetExt))) return false;
    presetName = clean; currentProgram = -1;
    return true;
}

bool ClatterKeysProcessor::loadUserPreset (const File& f)
{
    auto xml = parseXML (f);
    if (xml == nullptr || ! xml->hasTagName (kPresetTag)) return false;
    const auto t = ValueTree::fromXml (*xml);
    auto v = defaultValues();
    const auto* defs = paramDefs();
    for (int i = 0; i < NumParams; ++i)
        if (t.hasProperty (defs[i].id)) v[(size_t) i] = jlimit (defs[i].min, defs[i].max, (float) t[defs[i].id]);
    applyValues (v);
    presetName = f.getFileNameWithoutExtension(); currentProgram = -1;
    return true;
}

void ClatterKeysProcessor::stepPreset (int delta)
{
    const int nf = getNumPrograms();
    const auto users = userPresets();
    const int total = nf + users.size();
    int cur = currentProgram;
    if (cur < 0) { cur = nf; for (int i = 0; i < users.size(); ++i) if (users[i].getFileNameWithoutExtension() == presetName) cur = nf + i; }
    const int next = ((cur + delta) % total + total) % total;
    if (next < nf) loadFactoryPreset (next);
    else loadUserPreset (users[next - nf]);
}

// ---- state ---------------------------------------------------------------------------------

void ClatterKeysProcessor::getStateInformation (MemoryBlock& destData)
{
    ValueTree root (idState);
    root.setProperty (idTheme, themeIndex, nullptr);
    root.setProperty (idScale, uiScale, nullptr);
    root.setProperty (idPreset, presetName, nullptr);
    root.setProperty (idProgram, currentProgram, nullptr);
    root.addChild (apvts.copyState(), -1, nullptr);
    if (auto xml = root.createXml()) copyXmlToBinary (*xml, destData);
}

void ClatterKeysProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr) return;
    auto root = ValueTree::fromXml (*xml);
    if (! root.hasType (idState)) return;
    auto params = root.getChildWithName (apvts.state.getType());
    if (params.isValid()) apvts.replaceState (params);
    themeIndex = jlimit (0, (int) themes().size() - 1, (int) root.getProperty (idTheme, 0));
    uiScale = jlimit (0.75f, 1.5f, (float) root.getProperty (idScale, 1.0f));
    presetName = root.getProperty (idPreset, presetName).toString();
    currentProgram = (int) root.getProperty (idProgram, -1);
}
} // namespace ck

AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new ck::ClatterKeysProcessor(); }
