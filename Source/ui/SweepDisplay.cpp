#include "SweepDisplay.h"

#include <complex>

#include "Theme.h"

namespace onirique
{

using namespace theme;

namespace
{
    constexpr float kLowHz = 20.0f, kHighHz = 20000.0f;
    constexpr float kTopDb = 12.0f, kBottomDb = -24.0f;
    using Complex = std::complex<float>;

    /** The voices as they stand, and what is needed to work the response out. */
    struct Scene
    {
        mdx::Settings settings;
        double sampleRate = 48000.0;
        int count = 0;
        float gain[mdx::kMaxVoices] = {};
        float delayMs[mdx::kMaxVoices][2] = {};
        float cutoff[mdx::kMaxVoices][2] = {};
        float total = 1.0f;
    };

    Scene sceneOf (const ModBoxProcessor& processor)
    {
        Scene scene;
        scene.settings = processor.readSettings();
        scene.sampleRate = processor.getDisplaySampleRate();

        float heard = 0.0f;

        for (int k = 0; k < mdx::kMaxVoices; ++k)
            heard += processor.getVoiceGain (k);

        // Before any sound has gone through, the voices are drawn where they
        // would rest.
        const auto running = heard > 0.0f;
        float total = 0.0f;

        for (int k = 0; k < mdx::kMaxVoices; ++k)
        {
            const auto gain = running ? processor.getVoiceGain (k) : (k < scene.settings.voices ? 1.0f : 0.0f);

            if (gain <= 0.001f)
                continue;

            const auto i = scene.count++;
            scene.gain[i] = gain;
            total += gain;

            for (int c = 0; c < 2; ++c)
            {
                scene.delayMs[i][c] = running ? processor.getVoiceDelayMs (k, c) : mdx::restDelayMs (scene.settings, k);
                scene.cutoff[i][c] = (float) mdx::bbdCutoffHz (mdx::stagesOf (scene.settings.stages),
                                                               scene.delayMs[i][c] * 0.001, scene.sampleRate);
            }
        }

        scene.total = jmax (1.0f, total);
        return scene;
    }

    /** What comes out of each side for the same thing put into both, at one frequency. */
    void responseAt (const Scene& scene, float hz, float& leftDb, float& rightDb)
    {
        const auto& s = scene.settings;
        const auto analog = jlimit (0.0f, 1.0f, s.circuit);
        Complex taps[2];

        for (int i = 0; i < scene.count; ++i)
            for (int c = 0; c < 2; ++c)
            {
                auto voice = std::polar (scene.gain[i], -MathConstants<float>::twoPi * hz * scene.delayMs[i][c] * 0.001f);

                if (analog > 0.0f)
                {
                    const auto r = hz / scene.cutoff[i][c];
                    const auto filter = 1.0f / Complex (1.0f - r * r, r / (float) mdx::kBbdFilterQ);
                    voice *= (1.0f - analog) + analog * filter;
                }

                taps[c] += voice;
            }

        // The loop, with whatever of it crosses from one side to the other.
        const auto feedback = mdx::feedbackGain (s);
        const auto cross = jlimit (0.0f, 1.0f, s.cross);
        const Complex mean[2] = { taps[0] / scene.total, taps[1] / scene.total };
        const auto own = feedback * (1.0f - cross), across = feedback * cross;
        const auto determinant = (1.0f - own * mean[0]) * (1.0f - own * mean[1]) - across * across * mean[0] * mean[1];
        const Complex written[2] = { (1.0f - (own - across) * mean[1]) / determinant,
                                     (1.0f - (own - across) * mean[0]) / determinant };

        const auto dry = std::cos (s.mix * MathConstants<float>::halfPi);
        const auto wet = std::sin (s.mix * MathConstants<float>::halfPi) * mdx::driveMakeup (s) * mdx::feedbackMakeup (s) / std::sqrt (scene.total);
        const auto kept = s.keepHz > 20.5f ? 1.0f / (1.0f + std::pow (hz / s.keepHz, 4.0f)) : 0.0f;
        float* const results[2] = { &leftDb, &rightDb };

        for (int c = 0; c < 2; ++c)
        {
            const auto out = kept + (1.0f - kept) * (dry + wet * taps[c] * written[c]);
            *results[c] = Decibels::gainToDecibels (std::abs (out), -100.0f) + s.outDb;
        }
    }
}

SweepDisplay::SweepDisplay (ModBoxProcessor& p) : processor (p)
{
    setOpaque (false);
}

void SweepDisplay::paint (Graphics& g)
{
    const auto plot = getLocalBounds().toFloat().withTrimmedLeft (52.0f).withTrimmedRight (28.0f).withTrimmedTop (12.0f).withTrimmedBottom (24.0f);

    const auto scene = sceneOf (processor);
    const auto bypassed = scene.settings.bypass;

    auto xOfHz = [plot] (float hz) { return plot.getX() + plot.getWidth() * std::log (hz / kLowHz) / std::log (kHighHz / kLowHz); };
    auto yOfDb = [plot] (float db) { return plot.getY() + plot.getHeight() * (kTopDb - db) / (kTopDb - kBottomDb); };

    for (const auto& [hz, name] : std::initializer_list<std::pair<float, const char*>> { { 50.0f, "50" }, { 100.0f, "100" }, { 500.0f, "500" },
                                                                                        { 1000.0f, "1k" }, { 5000.0f, "5k" }, { 10000.0f, "10k" } })
    {
        sobre::vline (g, xOfHz (hz), plot.getY(), plot.getBottom(), sobre::grid);
        sobre::write (g, name, xOfHz (hz), plot.getBottom() + 17.0f, sobre::mono (11.0f), sobre::dim);
    }

    for (const auto db : { 12.0f, 0.0f, -12.0f, -24.0f })
    {
        sobre::hline (g, plot.getX(), plot.getRight(), yOfDb (db), db == 0.0f ? sobre::axis : sobre::grid);
        sobre::write (g, (db > 0.0f ? "+" : "") + String (roundToInt (db)), plot.getX() - 8.0f, yOfDb (db) + 4.0f, sobre::mono (11.0f), sobre::dim,
                      Justification::right);
    }

    // The two curves.
    // One point to the pixel: the comb of a long delay is finer than anything less.
    const auto steps = jlimit (200, 1600, roundToInt (plot.getWidth()));
    Path left, right;

    for (int i = 0; i < steps; ++i)
    {
        const auto hz = kLowHz * std::pow (kHighHz / kLowHz, (float) i / (float) (steps - 1));
        float l = 0.0f, r = 0.0f;
        responseAt (scene, hz, l, r);

        const auto x = xOfHz (hz);
        const auto yl = yOfDb (jlimit (kBottomDb - 6.0f, kTopDb + 6.0f, l));
        const auto yr = yOfDb (jlimit (kBottomDb - 6.0f, kTopDb + 6.0f, r));

        if (i == 0)
        {
            left.startNewSubPath (x, yl);
            right.startNewSubPath (x, yr);
        }
        else
        {
            left.lineTo (x, yl);
            right.lineTo (x, yr);
        }
    }

    {
        Graphics::ScopedSaveState state (g);
        g.reduceClipRegion (plot.toNearestInt());

        const auto strength = bypassed ? 0.3f : 1.0f;

        g.setColour (onirique::look::tint (0xffffb0b8).withAlpha (0.75f * strength));
        g.strokePath (right, PathStrokeType (1.4f, PathStrokeType::curved, PathStrokeType::rounded));
        g.setColour (sobre::accent().withAlpha (strength));
        g.strokePath (left, PathStrokeType (2.2f, PathStrokeType::curved, PathStrokeType::rounded));
    }

    const auto legend = [&] (float x, Colour colour, const char* name)
    {
        g.setColour (colour);
        g.fillEllipse (Rectangle<float> (8.0f, 8.0f).withCentre ({ x, plot.getY() + 4.0f }));
        sobre::write (g, name, x + 9.0f, plot.getY() + 8.0f, sobre::text (12.0f), sobre::ink, Justification::left);
    };
    legend (plot.getRight() - 62.0f, sobre::accent(), "L");
    legend (plot.getRight() - 28.0f, onirique::look::tint (0xffffb0b8), "R");
}

} // namespace onirique
