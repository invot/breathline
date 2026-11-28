// Console smoke harness: builds the real processor and editor without a host,
// runs a synthetic vocal through them, checks the invariants, and writes editor
// snapshots to PNG.

#include "PluginEditor.h"
#include "PluginProcessor.h"

#include <cmath>
#include <cstdio>
#include <memory>

namespace
{
    int failures = 0;

    void check (bool ok, const char* what)
    {
        std::fprintf (stderr, "%s  %s\n", ok ? "[ok]  " : "[FAIL]", what);

        if (! ok)
            ++failures;
    }

    constexpr double kSr = 48000.0;

    struct Rng
    {
        std::uint32_t s = 0x1234567u;

        float next()
        {
            s = s * 1664525u + 1013904223u;
            return (float) ((s >> 8) & 0xffffff) / 8388608.0f - 1.0f;
        }
    };

    struct OnePole
    {
        float z = 0.0f, a = 0.2f;
        float lp (float x) { z += a * (x - z); return z; }
    };

    /** A 4 s take: inhale, phrase, inhale, phrase, repeating. */
    struct TestVocal
    {
        void fill (float* l, float* r, int n)
        {
            for (int i = 0; i < n; ++i)
            {
                const double t = (double) (sampleIndex + i) / kSr;
                const double cycle = std::fmod (t, 2.0);
                float s = 0.0f;

                if (cycle > 0.18 && cycle < 0.52)
                {
                    const float env = std::sin (3.14159265f * (float) ((cycle - 0.18) / 0.34));
                    const float hp = noise.nextFloat() - hpFilter.lp (noise.nextFloat());
                    s = 0.10f * env * lp2.lp (lp1.lp (hp));
                }
                else if (cycle > 0.68 && cycle < 1.86)
                {
                    const double vibrato = 0.16 * std::sin (2.0 * 3.14159265 * 5.0 * t);
                    const double freq = 196.0 * std::pow (2.0, vibrato / 12.0);
                    phase += 2.0 * 3.14159265 * freq / kSr;

                    double tone = 0.0;

                    for (int h = 1; h <= 6; ++h)
                        tone += std::sin (phase * h) / (double) h;

                    const double edge = std::min (1.0, std::min ((cycle - 0.68) / 0.05, (1.86 - cycle) / 0.08));
                    s = (float) (0.16 * tone * edge);
                }

                l[i] = s;
                r[i] = s;
            }

            sampleIndex += n;
        }

        juce::Random noise { 0x51ee7u };
        OnePole hpFilter { 0.0f, 0.06f }, lp1 { 0.0f, 0.5f }, lp2 { 0.0f, 0.5f };
        double phase = 0.0;
        long long sampleIndex = 0;
    };

    bool savePng (juce::Component& component, const juce::File& file)
    {
        const auto image = component.createComponentSnapshot (component.getLocalBounds());

        file.deleteFile();
        juce::FileOutputStream out (file);

        return out.openedOk() && juce::PNGImageFormat().writeImageToStream (image, out);
    }
}

int main()
{
    juce::ScopedJuceInitialiser_GUI juceInit;

    bl::BreathlineProcessor proc;
    proc.setPlayConfigDetails (2, 2, kSr, 512);
    proc.prepareToPlay (kSr, 512);

    check (proc.reportedLatency() > 0, "the engine reports its lookahead");
    check (proc.getLatencySamples() == proc.reportedLatency(), "the host latency matches the engine");

    {
        const double expected = 0.120;
        const double actual = (double) proc.reportedLatency() / kSr;
        check (std::abs (actual - expected) < 0.005, "lookahead is 120 ms");
    }

    juce::AudioBuffer<float> buffer (2, 512);
    juce::MidiBuffer midi;
    TestVocal vocal;

    for (int block = 0; block < 800; ++block)
    {
        buffer.clear();
        vocal.fill (buffer.getWritePointer (0), buffer.getWritePointer (1), buffer.getNumSamples());
        proc.processBlock (buffer, midi);
    }

    std::fprintf (stderr, "        %d breaths found, %.2f s removed\n",
                  proc.breathCount(), proc.removedSeconds());

    check (proc.breathCount() >= 4, "a take of inhale/phrase pairs finds its inhales");
    check (proc.removedSeconds() > 0.5f, "removed time is accumulated");

    // Bypass must be the input exactly, once its lookahead is accounted for.
    {
        auto* bypass = proc.apvts.getParameter ("bypass");
        bypass->setValueNotifyingHost (1.0f);

        proc.prepareToPlay (kSr, 512);

        const int blocks = 80;
        const int latency = proc.reportedLatency();
        std::vector<float> input ((size_t) blocks * 512, 0.0f);
        std::vector<float> output ((size_t) blocks * 512, 0.0f);
        TestVocal again;

        for (int block = 0; block < blocks; ++block)
        {
            juce::AudioBuffer<float> wet (2, 512);
            again.fill (input.data() + (size_t) block * 512, wet.getWritePointer (1), 512);
            wet.copyFrom (0, 0, input.data() + (size_t) block * 512, 512);
            wet.copyFrom (1, 0, input.data() + (size_t) block * 512, 512);

            proc.processBlock (wet, midi);
            std::copy (wet.getReadPointer (0), wet.getReadPointer (0) + 512,
                       output.begin() + (long) block * 512);
        }

        float worst = 0.0f;

        for (size_t i = (size_t) latency; i < output.size(); ++i)
            worst = std::max (worst, std::abs (output[i] - input[i - (size_t) latency]));

        std::fprintf (stderr, "        bypass worst difference: %.9f\n", worst);
        check (worst < 1.0e-6f, "bypass is the latency-matched input");

        bypass->setValueNotifyingHost (0.0f);
    }

    // Parameters and state.
    {
        auto* tolerance = proc.apvts.getParameter ("tolerance");
        tolerance->setValueNotifyingHost (tolerance->convertTo0to1 (85.0f));

        juce::MemoryBlock state;
        proc.getStateInformation (state);

        tolerance->setValueNotifyingHost (tolerance->convertTo0to1 (10.0f));
        proc.setStateInformation (state.getData(), (int) state.getSize());

        check (std::abs (proc.apvts.getRawParameterValue ("tolerance")->load() - 85.0f) < 0.01f,
               "state round-trips the parameters");

        tolerance->setValueNotifyingHost (tolerance->convertTo0to1 (58.0f));
    }

    proc.prepareToPlay (kSr, 512);

    {
        const auto set = [&] (const char* id, float value)
        {
            auto* p = proc.apvts.getParameter (id);
            p->setValueNotifyingHost (p->convertTo0to1 (value));
        };
        const auto value = [&] (const char* id) { return proc.apvts.getRawParameterValue (id)->load(); };
        check (value ("inhaleEnabled") > 0.5f && value ("exhaleEnabled") < 0.5f,
               "new stage defaults retain the original sound");
        set ("inhaleEnabled", 0); set ("exhaleEnabled", 1); set ("exhaleReduction", -12);
        juce::MemoryBlock saved;
        proc.getStateInformation (saved);
        set ("inhaleEnabled", 1); set ("exhaleEnabled", 0); set ("exhaleReduction", -3);
        proc.setStateInformation (saved.getData(), (int) saved.getSize());
        check (value ("inhaleEnabled") < 0.5f && value ("exhaleEnabled") > 0.5f
            && std::abs (value ("exhaleReduction") + 12) < 0.01f,
               "independent switches and de-ess amount round-trip in session state");
        auto legacy = proc.apvts.copyState();
        for (const auto* id : { "inhaleEnabled", "exhaleEnabled", "exhaleReduction" })
            legacy.removeChild (legacy.getChildWithProperty ("id", id), nullptr);
        juce::MemoryBlock oldSession;
        { juce::MemoryOutputStream stream (oldSession, false); legacy.writeToStream (stream); }
        proc.setStateInformation (oldSession.getData(), (int) oldSession.getSize());
        check (value ("inhaleEnabled") > 0.5f && value ("exhaleEnabled") < 0.5f
            && std::abs (value ("exhaleReduction") + 9) < 0.01f,
               "legacy sessions restore Inhale on and Exhale off after editing new controls");
    }

    auto* editor = static_cast<bl::BreathlineEditor*> (proc.createEditor());
    check (editor != nullptr, "editor is created");

    if (editor != nullptr)
    {
        std::unique_ptr<bl::BreathlineEditor> owner (editor);
        editor->setVisible (true);
        editor->setSize (1120, 660);

        juce::MessageManager::getInstance()->runDispatchLoopUntil (120);

        check (editor->getMonitorSwitch().getSelected() == 0, "opens listening to the result");

        juce::TextButton* inhale = nullptr;
        juce::TextButton* exhale = nullptr;
        for (auto* child : editor->getChildren())
            if (auto* button = dynamic_cast<juce::TextButton*> (child))
            {
                if (button->getButtonText().startsWith ("INHALE")) inhale = button;
                if (button->getButtonText().startsWith ("EXHALE")) exhale = button;
            }
        check (inhale != nullptr && exhale != nullptr, "both stage switches are visible");
        if (inhale != nullptr && exhale != nullptr)
        {
            exhale->triggerClick();
            juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
            check (proc.apvts.getRawParameterValue ("exhaleEnabled")->load() > 0.5f
                && proc.apvts.getRawParameterValue ("inhaleEnabled")->load() > 0.5f,
                   "Exhale switch enables de-essing without disabling Inhale");
            inhale->triggerClick();
            juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
            check (proc.apvts.getRawParameterValue ("inhaleEnabled")->load() < 0.5f
                && proc.apvts.getRawParameterValue ("exhaleEnabled")->load() > 0.5f,
                   "Inhale switch disables only Inhale");
            proc.apvts.getParameter ("inhaleEnabled")->setValueNotifyingHost (1);
            proc.apvts.getParameter ("exhaleEnabled")->setValueNotifyingHost (0);
            juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
            check (inhale->getToggleState() && ! exhale->getToggleState(),
                   "stage switches follow host automation");
        }

        const auto snapshotDir = juce::SystemStats::getEnvironmentVariable ("BL_SNAPSHOT_DIR", {});

        if (snapshotDir.isNotEmpty())
        {
            juce::File dir (snapshotDir);
            dir.createDirectory();

            // Fill the map with the take we just played.
            TestVocal shotVocal;

            for (int block = 0; block < 800; ++block)
            {
                buffer.clear();
                shotVocal.fill (buffer.getWritePointer (0), buffer.getWritePointer (1), 512);
                proc.processBlock (buffer, midi);
            }

            juce::MessageManager::getInstance()->runDispatchLoopUntil (200);

            check (savePng (*editor, dir.getChildFile ("breathline.png")), "wrote breathline.png");

            if (auto* listen = proc.apvts.getParameter ("listen"))
            {
                listen->setValueNotifyingHost (listen->convertTo0to1 (1.0f));
                juce::MessageManager::getInstance()->runDispatchLoopUntil (200);

                check (editor->getMonitorSwitch().getSelected() == 1, "the switch follows the parameter");
                check (savePng (*editor, dir.getChildFile ("breathline-removed.png")),
                       "wrote breathline-removed.png");

                // Optional review shot: the smallest window, listening to the
                // original. Not written by default, so docs/ stays as it is.
                if (juce::SystemStats::getEnvironmentVariable ("BL_SNAPSHOT_EXTRA", {}).isNotEmpty())
                {
                    listen->setValueNotifyingHost (listen->convertTo0to1 (2.0f));
                    editor->setSize (980, 600);
                    juce::MessageManager::getInstance()->runDispatchLoopUntil (200);

                    check (savePng (*editor, dir.getChildFile ("breathline-compact.png")),
                           "wrote breathline-compact.png");

                    editor->setSize (1120, 660);
                }

                listen->setValueNotifyingHost (listen->convertTo0to1 (0.0f));
            }

            std::printf ("snapshots: %s\n", dir.getFullPathName().toRawUTF8());
        }
        else
        {
            std::printf ("set BL_SNAPSHOT_DIR to write editor snapshots\n");
        }
    }

    std::printf ("\n%s\n", failures == 0 ? "SMOKE CHECKS PASSED" : "SMOKE CHECKS FAILED");
    return failures == 0 ? 0 : 1;
}
