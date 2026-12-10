#include <juce_gui_extra/juce_gui_extra.h>
#include <BinaryData.h>
#include <cstring>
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
        : AudioProcessorEditor(p),
          processor(p),
          browser(juce::WebBrowserComponent::Options{}
              .withNativeIntegrationEnabled()
              .withOptionsFrom(inputRelay)
              .withOptionsFrom(outputRelay)
              .withOptionsFrom(bypassRelay)
              .withResourceProvider(
                  [](const juce::String& url)
                  -> std::optional<juce::WebBrowserComponent::Resource>
                  {
                      if (url == "/" || url == "/index.html")
                          return resource(BinaryData::index_html,
                              BinaryData::index_htmlSize, "text/html");

                      if (url == "/controls.js")
                          return resource(BinaryData::controls_js,
                              BinaryData::controls_jsSize, "text/javascript");

                      if (url == "/index.js")
                          return resource(BinaryData::index_js,
                              BinaryData::index_jsSize, "text/javascript");

                      if (url == "/check_native_interop.js")
                          return resource(BinaryData::check_native_interop_js,
                              BinaryData::check_native_interop_jsSize,
                              "text/javascript");

                      return std::nullopt;
                  })),
          inputAttachment(*p.state.getParameter("input"), inputRelay),
          outputAttachment(*p.state.getParameter("output"), outputRelay),
          bypassAttachment(*p.state.getParameter("bypass"), bypassRelay)
    {
        addAndMakeVisible(browser);
        setSize(500, 350);

        browser.goToURL(
            juce::WebBrowserComponent::getResourceProviderRoot());

        startTimerHz(30);
    }

    ~ManikeGainEditor() override
    {
        stopTimer();
    }

    void resized() override
    {
        browser.setBounds(getLocalBounds());
    }

private:
    static juce::WebBrowserComponent::Resource resource(
        const char* source, int size, const juce::String& mime)
    {
        std::vector<std::byte> data(static_cast<size_t>(size));
        std::memcpy(data.data(), source, static_cast<size_t>(size));

        return { std::move(data), mime };
    }

    void timerCallback() override
    {
        auto* levels = new juce::DynamicObject();

        levels->setProperty("left",
            processor.leftPeak.load());

        levels->setProperty("right",
            processor.rightPeak.load());

        browser.emitEventIfBrowserIsVisible(
            "meterData", juce::var(levels));
    }

    ManikeGainProcessor& processor;

    juce::WebSliderRelay inputRelay { "input" };
    juce::WebSliderRelay outputRelay { "output" };
    juce::WebToggleButtonRelay bypassRelay { "bypass" };

    juce::WebBrowserComponent browser;

    juce::WebSliderParameterAttachment inputAttachment;
    juce::WebSliderParameterAttachment outputAttachment;
    juce::WebToggleButtonParameterAttachment bypassAttachment;
};

juce::AudioProcessorEditor* ManikeGainProcessor::createEditor()
{
    return new ManikeGainEditor(*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new ManikeGainProcessor();
}
