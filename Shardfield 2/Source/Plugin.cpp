#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include "Engine.h"

namespace {
struct Spec { const char* id; const char* name; float lo, hi, def, mid; const char* unit; };
// Order matters: presets and the panel use it.
const Spec specs[] = {
    {"grain",     "Grain Size", 10, 500, 120, 100, "ms"},
    {"density",   "Density",    1, 60, 12, 12, "/s"},
    {"pitch",     "Pitch",      -24, 24, 0, 0, "st"},
    {"spray",     "Spray",      0, 1, 0.2f, 0, ""},
    {"reverse",   "Reverse",    0, 1, 0, 0, ""},
    {"spread",    "Spread",     0, 1, 0.5f, 0, ""},
    {"grainmix",  "Grain Mix",  0, 1, 0.7f, 0, ""},
    {"cutoff",    "Cutoff",     40, 20000, 18000, 1000, "Hz"},
    {"res",       "Resonance",  0, 1, 0.1f, 0, ""},
    {"drive",     "Drive",      0, 1, 0, 0, ""},
    {"delaytime", "Delay Time", 1, 2000, 375, 300, "ms"},
    {"feedback",  "Feedback",   0, 0.95f, 0.35f, 0, ""},
    {"delaymix",  "Delay Mix",  0, 1, 0.2f, 0, ""},
    {"size",      "Room Size",  0, 1, 0.6f, 0, ""},
    {"reverbmix", "Reverb Mix", 0, 1, 0.25f, 0, ""},
    {"output",    "Output",     -24, 12, 0, 0, "dB"},
};
constexpr int numSpecs = (int) std::size(specs);

struct Preset { const char* name; float v[numSpecs]; };
const Preset presets[] = {
    {"Default",      {120,12,0,  .2f,0,  .5f,.7f, 18000,.1f,0,   375,.35f,.2f, .6f,.25f,0}},
    {"Shimmer Cloud",{250,25,12, .5f,.2f,.9f,.6f, 12000,.1f,0,   500,.5f, .3f, .9f,.5f, -2}},
    {"Tape Stutter", {90, 11,0,  .1f,0,  .2f,1,   6000, .2f,.35f,187,.55f,.35f,.3f,.1f, -2}},
    {"Reverse Haze", {350,9, 0,  .4f,1,  .8f,.85f,5000, .15f,.1f,600,.5f, .3f, .8f,.45f,-1}},
    {"Octave Down",  {180,16,-12,.1f,0,  .3f,.6f, 3500, .3f,.4f, 375,.3f, .15f,.5f,.2f, -2}},
    {"Broken Radio", {30, 35,7,  .8f,.3f,1,  .9f, 2500, .7f,.7f, 120,.6f, .3f, .2f,.15f,-6}},
};
constexpr int numPresets = (int) std::size(presets);

juce::AudioProcessorValueTreeState::ParameterLayout makeLayout() {
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    for (auto& s : specs) {
        juce::NormalisableRange<float> range(s.lo, s.hi);
        if (s.mid > 0) range.setSkewForCentre(s.mid);
        layout.add(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID{s.id, 1}, s.name, range, s.def,
            juce::AudioParameterFloatAttributes().withLabel(s.unit)));
    }
    layout.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"freeze", 1}, "Freeze", false));
    return layout;
}
}

class Shardfield : public juce::AudioProcessor {
public:
    Shardfield()
        : AudioProcessor(BusesProperties().withInput("Input", juce::AudioChannelSet::stereo(), true)
                                          .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
          state(*this, nullptr, "Shardfield", makeLayout()) {
        for (int i = 0; i < numSpecs; ++i) raw[i] = state.getRawParameterValue(specs[i].id);
        freeze = state.getRawParameterValue("freeze");
    }

    void prepareToPlay(double sr, int) override { engine.prepare(sr); }
    void releaseResources() override {}
    void reset() override { engine.reset(); }
    bool isBusesLayoutSupported(const BusesLayout& l) const override {
        return l.getMainInputChannelSet() == juce::AudioChannelSet::stereo()
            && l.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
    }

    void processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) override {
        juce::ScopedNoDenormals noDenormals;
        if (buffer.getNumChannels() < 2) return;
        auto v = [this](int i) { return raw[i]->load(); };
        shard::Params p{v(0), v(1), v(2), v(3), v(4), v(5), v(6), freeze->load() > 0.5f,
                        v(7), v(8), v(9), v(10), v(11), v(12), v(13), v(14), v(15)};
        engine.process(buffer.getWritePointer(0), buffer.getWritePointer(1), buffer.getNumSamples(), p);
    }

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Shardfield"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 8.0; }

    int getNumPrograms() override { return numPresets; }
    int getCurrentProgram() override { return program; }
    const juce::String getProgramName(int i) override {
        return juce::isPositiveAndBelow(i, numPresets) ? presets[i].name : "";
    }
    void changeProgramName(int, const juce::String&) override {}
    void setCurrentProgram(int i) override {
        if (!juce::isPositiveAndBelow(i, numPresets)) return;
        program = i;
        for (int k = 0; k < numSpecs; ++k) {
            auto* param = state.getParameter(specs[k].id);
            param->setValueNotifyingHost(param->convertTo0to1(presets[i].v[k]));
        }
        state.getParameter("freeze")->setValueNotifyingHost(0.f);
    }

    void getStateInformation(juce::MemoryBlock& dest) override {
        auto tree = state.copyState();
        tree.setProperty("program", program, nullptr);
        if (auto xml = tree.createXml()) copyXmlToBinary(*xml, dest);
    }
    void setStateInformation(const void* data, int size) override {
        if (auto xml = getXmlFromBinary(data, size))
            if (xml->hasTagName("Shardfield")) {
                auto tree = juce::ValueTree::fromXml(*xml);
                program = juce::jlimit(0, numPresets - 1, (int) tree.getProperty("program", 0));
                state.replaceState(tree);
            }
    }

    juce::AudioProcessorValueTreeState state;

private:
    shard::Engine engine;
    std::atomic<float>* raw[numSpecs]{};
    std::atomic<float>* freeze = nullptr;
    int program = 0;
};

class Panel : public juce::AudioProcessorEditor {
public:
    explicit Panel(Shardfield& owner) : AudioProcessorEditor(owner), plugin(owner) {
        const auto accent = juce::Colour(0xff7ef0c4);
        for (int i = 0; i < numSpecs; ++i) {
            auto& k = knobs[i];
            k.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
            k.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 80, 18);
            k.setColour(juce::Slider::rotarySliderFillColourId, accent);
            k.setColour(juce::Slider::thumbColourId, accent);
            addAndMakeVisible(k);
            links[i] = std::make_unique<SliderLink>(plugin.state, specs[i].id, k);
            k.textFromValueFunction = [i](double v) {
                const bool whole = specs[i].hi > 30;
                return juce::String(v, whole ? 0 : 2) + " " + specs[i].unit;
            };
            k.updateText();
            names[i].setText(specs[i].name, juce::dontSendNotification);
            names[i].setJustificationType(juce::Justification::centred);
            addAndMakeVisible(names[i]);
        }
        for (int i = 0; i < numPresets; ++i) menu.addItem(presets[i].name, i + 1);
        menu.setSelectedId(plugin.getCurrentProgram() + 1, juce::dontSendNotification);
        menu.onChange = [this] { plugin.setCurrentProgram(menu.getSelectedId() - 1); };
        addAndMakeVisible(menu);
        freezeButton.setButtonText("Freeze");
        freezeButton.setClickingTogglesState(true);
        freezeButton.setColour(juce::TextButton::buttonOnColourId, accent.darker(0.6f));
        addAndMakeVisible(freezeButton);
        freezeLink = std::make_unique<ButtonLink>(plugin.state, "freeze", freezeButton);
        setSize(800, 400);
    }

    void paint(juce::Graphics& g) override {
        g.fillAll(juce::Colour(0xff14161c));
        g.setColour(juce::Colours::white);
        g.setFont(24.f);
        g.drawText("SHARDFIELD", 16, 8, 240, 36, juce::Justification::centredLeft);
    }

    void resized() override {
        menu.setBounds(470, 12, 200, 28);
        freezeButton.setBounds(682, 12, 100, 28);
        for (int i = 0; i < numSpecs; ++i) {
            const int x = (i % 8) * 100, y = 60 + (i / 8) * 165;
            names[i].setBounds(x, y, 100, 20);
            knobs[i].setBounds(x + 6, y + 22, 88, 120);
        }
    }

private:
    using SliderLink = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonLink = juce::AudioProcessorValueTreeState::ButtonAttachment;
    Shardfield& plugin;
    juce::Slider knobs[numSpecs];
    juce::Label names[numSpecs];
    juce::ComboBox menu;
    juce::TextButton freezeButton;
    std::unique_ptr<SliderLink> links[numSpecs];
    std::unique_ptr<ButtonLink> freezeLink;
};

juce::AudioProcessorEditor* Shardfield::createEditor() { return new Panel(*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new Shardfield(); }
