#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_dsp/juce_dsp.h>

class Screamer : public juce::AudioProcessor
{
public:
    Screamer()
        : AudioProcessor (BusesProperties().withInput ("In", juce::AudioChannelSet::stereo())
                                           .withOutput ("Out", juce::AudioChannelSet::stereo())),
          state (*this, nullptr, "state", layout()) {}

    static juce::AudioProcessorValueTreeState::ParameterLayout layout()
    {
        juce::AudioProcessorValueTreeState::ParameterLayout l;
        for (auto name : { "Drive", "Tone", "Level" })
            l.add (std::make_unique<juce::AudioParameterFloat> (
                juce::ParameterID { name, 1 }, name, juce::NormalisableRange<float> (0.0f, 10.0f, 0.1f), 5.0f));
        return l;
    }

    bool isBusesLayoutSupported (const BusesLayout& b) const override
    {
        auto out = b.getMainOutputChannelSet();
        return out == b.getMainInputChannelSet()
            && (out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo());
    }

    void prepareToPlay (double sampleRate, int blockSize) override
    {
        os.initProcessing ((size_t) blockSize);
        os.reset();
        fs = sampleRate * 4.0;
        for (auto& c : ch) c = {};
        setLatencySamples (juce::roundToInt (os.getLatencyInSamples()));
    }
    void releaseResources() override {}

    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) override
    {
        juce::ScopedNoDenormals noDenormals;
        const double d = *state.getRawParameterValue ("Drive") / 10.0;
        const double t = *state.getRawParameterValue ("Tone") / 10.0;
        const double v = *state.getRawParameterValue ("Level") / 10.0;

        const double rf = 51000.0 + 500000.0 * d * d;
        const double gain = rf / 4700.0;
        const double aHp = coeff (720.0);
        const double aFb = coeff (1.0 / (juce::MathConstants<double>::twoPi * rf * 51.0e-12));
        const double aLp = coeff (723.0);
        const double bright = 0.05 + 0.95 * t * t;

        juce::dsp::AudioBlock<float> block (buffer);
        auto up = os.processSamplesUp (block);

        for (size_t n = 0; n < up.getNumChannels(); ++n)
        {
            auto& s = ch[n];
            auto* data = up.getChannelPointer (n);

            for (size_t i = 0; i < up.getNumSamples(); ++i)
            {
                const double x = data[i];
                s.hp += aHp * (x - s.hp);
                s.fb += aFb * ((x - s.hp) * gain - s.fb);
                const double y = x + 0.6 * std::tanh (s.fb / 0.6);
                s.lp += aLp * (y - s.lp);
                const double toned = s.lp + bright * (y - s.lp);
                s.dcOut = toned - s.dcIn + 0.9998 * s.dcOut;
                s.dcIn = toned;
                data[i] = (float) (s.dcOut * v * v * 2.0);
            }
        }
        os.processSamplesDown (block);
    }

    juce::AudioProcessorEditor* createEditor() override { return new juce::GenericAudioProcessorEditor (*this); }
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "GreenScreamer"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& dest) override
    {
        if (auto xml = state.copyState().createXml()) copyXmlToBinary (*xml, dest);
    }
    void setStateInformation (const void* data, int size) override
    {
        if (auto xml = getXmlFromBinary (data, size)) state.replaceState (juce::ValueTree::fromXml (*xml));
    }

private:
    struct Channel { double hp = 0, fb = 0, lp = 0, dcIn = 0, dcOut = 0; };
    double coeff (double f) const { return 1.0 - std::exp (-juce::MathConstants<double>::twoPi * juce::jmin (f, fs * 0.45) / fs); }

    juce::AudioProcessorValueTreeState state;
    juce::dsp::Oversampling<float> os { 2, 2, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, true };
    Channel ch[2];
    double fs = 176400.0;
};

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new Screamer(); }
