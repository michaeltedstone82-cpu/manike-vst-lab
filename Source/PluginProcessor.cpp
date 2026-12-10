#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_dsp/juce_dsp.h>

class ManikeGainProcessor : public juce::AudioProcessor
{
public:
    ManikeGainProcessor()
        : AudioProcessor(BusesProperties()
            .withInput("Input", juce::AudioChannelSet::stereo(), true)
            .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
          state(*this, nullptr, "PARAMETERS", createParameters())
    {
    }

    static juce::AudioProcessorValueTreeState::ParameterLayout
    createParameters()
    {
        juce::AudioProcessorValueTreeState::ParameterLayout layout;

        layout.add(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID{"input", 1}, "Input Gain",
            juce::NormalisableRange<float>(-60.0f, 12.0f, 0.1f),
            0.0f));

        layout.add(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID{"output", 1}, "Output Gain",
            juce::NormalisableRange<float>(-60.0f, 12.0f, 0.1f),
            0.0f));

        layout.add(std::make_unique<juce::AudioParameterBool>(
            juce::ParameterID{"bypass", 1}, "Bypass", false));

        return layout;
    }

    const juce::String getName() const override
    {
        return "Manike Gain";
    }

    void prepareToPlay(double sampleRate, int) override
    {
        gain.reset(sampleRate, 0.02);
        gain.setCurrentAndTargetValue(getTargetGain());
    }

    void releaseResources() override {}

    bool isBusesLayoutSupported(
        const BusesLayout& layouts) const override
    {
        auto output = layouts.getMainOutputChannelSet();

        return (output == juce::AudioChannelSet::mono()
             || output == juce::AudioChannelSet::stereo())
             && layouts.getMainInputChannelSet() == output;
    }

    float getTargetGain()
    {
        if (state.getRawParameterValue("bypass")->load() > 0.5f)
            return 1.0f;

        return juce::Decibels::decibelsToGain(
            state.getRawParameterValue("input")->load()
            + state.getRawParameterValue("output")->load());
    }

    void processBlock(juce::AudioBuffer<float>& buffer,
                      juce::MidiBuffer&) override
    {
        juce::ScopedNoDenormals noDenormals;

        gain.setTargetValue(getTargetGain());

        for (int sample = 0; sample < buffer.getNumSamples(); ++sample)
        {
            const auto g = gain.getNextValue();

            for (int channel = 0;
                 channel < buffer.getNumChannels(); ++channel)
            {
                buffer.setSample(channel, sample,
                    buffer.getSample(channel, sample) * g);
            }
        }

        leftPeak.store(buffer.getMagnitude(
            0, 0, buffer.getNumSamples()));

        rightPeak.store(buffer.getMagnitude(
            buffer.getNumChannels() > 1 ? 1 : 0,
            0, buffer.getNumSamples()));
    }

    bool hasEditor() const override { return true; }

    juce::AudioProcessorEditor* createEditor() override;

    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}

    const juce::String getProgramName(int) override { return {}; }

    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& dest) override
    {
        auto xml = state.copyState().createXml();
        copyXmlToBinary(*xml, dest);
    }

    void setStateInformation(const void* data, int size) override
    {
        auto xml = getXmlFromBinary(data, size);

        if (xml && xml->hasTagName(state.state.getType()))
            state.replaceState(juce::ValueTree::fromXml(*xml));
    }

    juce::AudioProcessorValueTreeState state;
    std::atomic<float> leftPeak{0.0f};
    std::atomic<float> rightPeak{0.0f};

private:
    juce::SmoothedValue<float> gain;
};

class ManikeGainEditor : public juce::AudioProcessorEditor,
                         private juce::Timer
{
public:
    explicit ManikeGainEditor(ManikeGainProcessor& p)
        : AudioProcessorEditor(p), processor(p),
          inputAttachment(p.state, "input", input),
          outputAttachment(p.state, "output", output),
          bypassAttachment(p.state, "bypass", bypass)
    {
        for (auto* slider : {&input, &output})
        {
            slider->setSliderStyle(
                juce::Slider::RotaryHorizontalVerticalDrag);
            slider->setTextBoxStyle(
                juce::Slider::TextBoxBelow, false, 90, 24);
            slider->setTextValueSuffix(" dB");
            addAndMakeVisible(*slider);
        }

        bypass.setButtonText("Bypass");
        addAndMakeVisible(bypass);

        setSize(420, 280);
        startTimerHz(30);
    }

    void paint(juce::Graphics& g) override
    {
        g.fillAll(juce::Colour(0xff151a21));

        g.setColour(juce::Colours::white);
        g.setFont(22.0f);
        g.drawText("MANIKE GAIN", 20, 12, 380, 32,
                   juce::Justification::centredLeft);

        g.setFont(13.0f);
        g.drawText("INPUT", 25, 55, 130, 20,
                   juce::Justification::centred);
        g.drawText("OUTPUT", 170, 55, 130, 20,
                   juce::Justification::centred);

        drawMeter(g, 335, leftDisplay);
        drawMeter(g, 360, rightDisplay);
    }

    void resized() override
    {
        input.setBounds(25, 75, 130, 145);
        output.setBounds(170, 75, 130, 145);
        bypass.setBounds(25, 235, 130, 25);
    }

private:
    void timerCallback() override
    {
        leftDisplay = juce::jmax(
            processor.leftPeak.load(), leftDisplay * 0.85f);

        rightDisplay = juce::jmax(
            processor.rightPeak.load(), rightDisplay * 0.85f);

        repaint();
    }

    void drawMeter(juce::Graphics& g, int x, float peak)
    {
        const float db = juce::Decibels::gainToDecibels(peak);
        const float level = juce::jlimit(
            0.0f, 1.0f, (db + 60.0f) / 60.0f);

        g.setColour(juce::Colour(0xff303943));
        g.fillRoundedRectangle((float)x, 65.0f, 15.0f, 155.0f, 3.0f);

        g.setColour(db >= 0.0f ? juce::Colours::red
                              : juce::Colour(0xff55d6aa));

        const float height = level * 155.0f;

        g.fillRoundedRectangle(
            (float)x, 220.0f - height, 15.0f, height, 3.0f);
    }

    ManikeGainProcessor& processor;
    juce::Slider input, output;
    juce::ToggleButton bypass;

    juce::AudioProcessorValueTreeState::SliderAttachment
        inputAttachment, outputAttachment;

    juce::AudioProcessorValueTreeState::ButtonAttachment
        bypassAttachment;

    float leftDisplay = 0.0f;
    float rightDisplay = 0.0f;
};

juce::AudioProcessorEditor* ManikeGainProcessor::createEditor()
{
    return new ManikeGainEditor(*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new ManikeGainProcessor();
}
