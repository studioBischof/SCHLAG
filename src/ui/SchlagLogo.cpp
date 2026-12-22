#include "SchlagLogo.h"

namespace schlagui
{
namespace
{
struct Point2
{
    float x, y;
};

// Red burst line outline in template coordinates (261 x 129). Clean 28-point
// polygon with sharp corners only: every long edge keeps its traced angle and
// each corner (outer spike, inner notch, valley) is the exact intersection of
// its two adjacent edges, so no bevels, staircases or intermediate points are
// left. The bottom outer edge and the far-left near-vertical outer edge run
// straight into their corner.
//
// Directional echo (KLANG-style staged transparency): the burst is drawn as
// three stacked copies along the explosion direction (burst centroid to the
// big upper-right spike tip, ~13 o'clock): outer 38 %, middle 62 %, core
// 100 %. The copies are true semi-transparent fills, so where the 62 % copy
// overlaps the 38 % copy the alphas combine to ~76 %.
constexpr Point2 kSchlagBurstPoints[] = {
    { 201.76f, 85.91f }, { 200.31f, 82.19f }, { 208.14f, 81.84f },
    { 201.16f, 75.82f }, { 221.73f, 70.29f }, { 201.09f, 64.94f },
    { 208.19f, 59.44f }, { 199.81f, 58.94f }, { 210.69f, 41.19f },
    { 190.87f, 53.32f }, { 190.31f, 35.69f }, { 183.56f, 46.56f },
    { 179.06f, 41.56f }, { 178.69f, 45.56f }, { 175.12f, 48.18f },
    { 176.31f, 29.94f }, { 182.31f, 38.31f }, { 195.12f, 14.82f },
    { 195.94f, 36.31f }, { 202.19f, 31.69f }, { 201.44f, 39.44f },
    { 228.99f, 23.20f }, { 211.19f, 52.44f }, { 226.06f, 51.56f },
    { 214.44f, 62.31f }, { 242.90f, 70.10f }, { 213.69f, 78.69f },
    { 225.06f, 88.94f },
};

// Echo offsets in template units along the explosion direction (centroid
// (207.18, 53.02) -> upper-right spike tip (228.99, 23.20), unit vector
// (0.5904, -0.8071)): 2.4 and 4.8 units. Mirrors ECHO_SHIFTS in
// preview/logo_vector/generate_vector_logo.py.
constexpr float kSchlagEchoShift1X = 1.42f;
constexpr float kSchlagEchoShift1Y = -1.94f;
constexpr float kSchlagEchoShift2X = 2.83f;
constexpr float kSchlagEchoShift2Y = -3.87f;
constexpr float kSchlagEchoAlpha1 = 0.62f;
constexpr float kSchlagEchoAlpha2 = 0.38f;

// "SCHLAG" wordmark outlines, converted from Roboto Black (Apache 2.0) to
// template coordinates: baseline y = 84, pen start x = 19, 44.3 px, tracking
// +0.25 px. Kept as path commands so no font has to be installed at runtime.
// Mirrors WORDMARK in preview/logo_vector/generate_vector_logo.py.
enum class Op : unsigned char { moveTo, lineTo, quadTo, close };

struct Cmd
{
    Op op;
    float a, b, c, d;

    static constexpr Cmd moveTo (float x, float y) noexcept
    {
        return { Op::moveTo, x, y, 0.0f, 0.0f };
    }

    static constexpr Cmd lineTo (float x, float y) noexcept
    {
        return { Op::lineTo, x, y, 0.0f, 0.0f };
    }

    static constexpr Cmd quadTo (float cx, float cy, float x, float y) noexcept
    {
        return { Op::quadTo, cx, cy, x, y };
    }

    static constexpr Cmd close() noexcept
    {
        return { Op::close, 0.0f, 0.0f, 0.0f, 0.0f };
    }
};

constexpr Cmd kSchlagWordmarkCommands[] = {
    // S
    Cmd::moveTo (37.62f, 75.63f),
    Cmd::quadTo (37.62f, 73.96f, 36.45f, 73.03f),
    Cmd::quadTo (35.27f, 72.10f, 32.30f, 71.11f),
    Cmd::quadTo (29.34f, 70.11f, 27.46f, 69.18f),
    Cmd::quadTo (21.34f, 66.18f, 21.34f, 60.92f),
    Cmd::quadTo (21.34f, 58.30f, 22.86f, 56.30f),
    Cmd::quadTo (24.39f, 54.30f, 27.18f, 53.19f),
    Cmd::quadTo (29.97f, 52.07f, 33.45f, 52.07f),
    Cmd::quadTo (36.85f, 52.07f, 39.54f, 53.28f),
    Cmd::quadTo (42.23f, 54.50f, 43.72f, 56.73f),
    Cmd::quadTo (45.22f, 58.97f, 45.22f, 61.85f),
    Cmd::lineTo (37.65f, 61.85f),
    Cmd::quadTo (37.65f, 59.92f, 36.47f, 58.86f),
    Cmd::quadTo (35.29f, 57.81f, 33.28f, 57.81f),
    Cmd::quadTo (31.24f, 57.81f, 30.06f, 58.70f),
    Cmd::quadTo (28.89f, 59.60f, 28.89f, 60.98f),
    Cmd::quadTo (28.89f, 62.20f, 30.18f, 63.18f),
    Cmd::quadTo (31.48f, 64.16f, 34.75f, 65.21f),
    Cmd::quadTo (38.01f, 66.26f, 40.11f, 67.47f),
    Cmd::quadTo (45.22f, 70.42f, 45.22f, 75.59f),
    Cmd::quadTo (45.22f, 79.72f, 42.10f, 82.07f),
    Cmd::quadTo (38.99f, 84.43f, 33.56f, 84.43f),
    Cmd::quadTo (29.73f, 84.43f, 26.62f, 83.06f),
    Cmd::quadTo (23.52f, 81.69f, 21.95f, 79.30f),
    Cmd::quadTo (20.38f, 76.91f, 20.38f, 73.79f),
    Cmd::lineTo (28.00f, 73.79f),
    Cmd::quadTo (28.00f, 76.32f, 29.31f, 77.52f),
    Cmd::quadTo (30.62f, 78.72f, 33.56f, 78.72f),
    Cmd::quadTo (35.44f, 78.72f, 36.53f, 77.91f),
    Cmd::quadTo (37.62f, 77.10f, 37.62f, 75.63f),
    Cmd::close(),
    // C
    Cmd::moveTo (74.84f, 73.34f),
    Cmd::quadTo (74.69f, 76.62f, 73.07f, 79.14f),
    Cmd::quadTo (71.45f, 81.66f, 68.51f, 83.05f),
    Cmd::quadTo (65.58f, 84.43f, 61.82f, 84.43f),
    Cmd::quadTo (55.61f, 84.43f, 52.04f, 80.39f),
    Cmd::quadTo (48.47f, 76.34f, 48.47f, 68.97f),
    Cmd::lineTo (48.47f, 67.41f),
    Cmd::quadTo (48.47f, 62.78f, 50.08f, 59.31f),
    Cmd::quadTo (51.70f, 55.84f, 54.72f, 53.94f),
    Cmd::quadTo (57.75f, 52.05f, 61.73f, 52.05f),
    Cmd::quadTo (67.47f, 52.05f, 70.95f, 55.07f),
    Cmd::quadTo (74.43f, 58.09f, 74.91f, 63.39f),
    Cmd::lineTo (67.34f, 63.39f),
    Cmd::quadTo (67.25f, 60.51f, 65.89f, 59.25f),
    Cmd::quadTo (64.52f, 58.00f, 61.73f, 58.00f),
    Cmd::quadTo (58.90f, 58.00f, 57.58f, 60.12f),
    Cmd::quadTo (56.26f, 62.24f, 56.20f, 66.89f),
    Cmd::lineTo (56.20f, 69.12f),
    Cmd::quadTo (56.20f, 74.16f, 57.46f, 76.32f),
    Cmd::quadTo (58.73f, 78.48f, 61.82f, 78.48f),
    Cmd::quadTo (64.44f, 78.48f, 65.82f, 77.25f),
    Cmd::quadTo (67.21f, 76.02f, 67.29f, 73.34f),
    Cmd::close(),
    // H
    Cmd::moveTo (105.01f, 84.00f),
    Cmd::lineTo (97.46f, 84.00f),
    Cmd::lineTo (97.46f, 70.85f),
    Cmd::lineTo (86.27f, 70.85f),
    Cmd::lineTo (86.27f, 84.00f),
    Cmd::lineTo (78.68f, 84.00f),
    Cmd::lineTo (78.68f, 52.51f),
    Cmd::lineTo (86.27f, 52.51f),
    Cmd::lineTo (86.27f, 65.01f),
    Cmd::lineTo (97.46f, 65.01f),
    Cmd::lineTo (97.46f, 52.51f),
    Cmd::lineTo (105.01f, 52.51f),
    Cmd::close(),
    // L
    Cmd::moveTo (117.65f, 78.16f),
    Cmd::lineTo (130.87f, 78.16f),
    Cmd::lineTo (130.87f, 84.00f),
    Cmd::lineTo (110.06f, 84.00f),
    Cmd::lineTo (110.06f, 52.51f),
    Cmd::lineTo (117.65f, 52.51f),
    Cmd::close(),
    // A
    Cmd::moveTo (152.21f, 78.12f),
    Cmd::lineTo (141.80f, 78.12f),
    Cmd::lineTo (139.99f, 84.00f),
    Cmd::lineTo (131.87f, 84.00f),
    Cmd::lineTo (143.43f, 52.51f),
    Cmd::lineTo (150.56f, 52.51f),
    Cmd::lineTo (162.20f, 84.00f),
    Cmd::lineTo (154.05f, 84.00f),
    Cmd::close(),
    Cmd::moveTo (143.62f, 72.25f),
    Cmd::lineTo (150.39f, 72.25f),
    Cmd::lineTo (146.99f, 61.33f),
    Cmd::close(),
    // G
    Cmd::moveTo (190.53f, 80.11f),
    Cmd::quadTo (188.78f, 82.05f, 185.40f, 83.24f),
    Cmd::quadTo (182.03f, 84.43f, 178.00f, 84.43f),
    Cmd::quadTo (171.82f, 84.43f, 168.12f, 80.65f),
    Cmd::quadTo (164.42f, 76.86f, 164.16f, 70.11f),
    Cmd::lineTo (164.14f, 67.39f),
    Cmd::quadTo (164.14f, 62.74f, 165.78f, 59.27f),
    Cmd::quadTo (167.43f, 55.79f, 170.49f, 53.92f),
    Cmd::quadTo (173.55f, 52.05f, 177.57f, 52.05f),
    Cmd::quadTo (183.45f, 52.05f, 186.71f, 54.74f),
    Cmd::quadTo (189.97f, 57.44f, 190.51f, 62.78f),
    Cmd::lineTo (183.20f, 62.78f),
    Cmd::quadTo (182.81f, 60.14f, 181.51f, 59.02f),
    Cmd::quadTo (180.21f, 57.89f, 177.83f, 57.89f),
    Cmd::quadTo (174.98f, 57.89f, 173.42f, 60.31f),
    Cmd::quadTo (171.86f, 62.74f, 171.84f, 67.24f),
    Cmd::lineTo (171.84f, 69.14f),
    Cmd::quadTo (171.84f, 73.86f, 173.45f, 76.22f),
    Cmd::quadTo (175.06f, 78.59f, 178.52f, 78.59f),
    Cmd::quadTo (181.49f, 78.59f, 182.94f, 77.27f),
    Cmd::lineTo (182.94f, 72.38f),
    Cmd::lineTo (177.66f, 72.38f),
    Cmd::lineTo (177.66f, 67.17f),
    Cmd::lineTo (190.53f, 67.17f),
    Cmd::close(),
};
} // namespace

juce::Path SchlagLogo::createBurstPath()
{
    juce::Path path;
    constexpr auto count = (int) (sizeof (kSchlagBurstPoints)
                                  / sizeof (kSchlagBurstPoints[0]));
    path.startNewSubPath (kSchlagBurstPoints[0].x, kSchlagBurstPoints[0].y);
    for (int i = 1; i < count; ++i)
        path.lineTo (kSchlagBurstPoints[i].x, kSchlagBurstPoints[i].y);
    path.closeSubPath();
    return path;
}

juce::Path SchlagLogo::createWordmarkPath()
{
    juce::Path path;
    for (const auto& cmd : kSchlagWordmarkCommands)
    {
        switch (cmd.op)
        {
            case Op::moveTo: path.startNewSubPath (cmd.a, cmd.b); break;
            case Op::lineTo: path.lineTo (cmd.a, cmd.b); break;
            case Op::quadTo: path.quadraticTo (cmd.a, cmd.b, cmd.c, cmd.d); break;
            case Op::close:  path.closeSubPath(); break;
        }
    }
    return path;
}

void SchlagLogo::draw (juce::Graphics& g,
                       juce::Colour wordmarkColour,
                       juce::Colour highlightColour)
{
    static const juce::Path burst = createBurstPath();
    static const juce::Path wordmark = createWordmarkPath();

    // Burst first (outer echo layer, middle echo layer, solid core), wordmark
    // on top. The echo copies are true semi-transparent fills, so overlapping
    // layers combine their alpha like the KLANG sine-wave logo.
    g.setColour (highlightColour.withMultipliedAlpha (kSchlagEchoAlpha2));
    g.fillPath (burst, juce::AffineTransform::translation (kSchlagEchoShift2X,
                                                          kSchlagEchoShift2Y));

    g.setColour (highlightColour.withMultipliedAlpha (kSchlagEchoAlpha1));
    g.fillPath (burst, juce::AffineTransform::translation (kSchlagEchoShift1X,
                                                          kSchlagEchoShift1Y));

    g.setColour (highlightColour);
    g.fillPath (burst);

    g.setColour (wordmarkColour);
    g.fillPath (wordmark);
}

void SchlagLogo::paint (juce::Graphics& g,
                        juce::Rectangle<float> target,
                        juce::Colour wordmarkColour,
                        juce::Colour highlightColour)
{
    const auto ink = getInkBounds();
    const float scale = juce::jmin (target.getWidth() / ink.getWidth(),
                                    target.getHeight() / ink.getHeight());
    if (scale <= 0.0f)
        return;

    const float w = ink.getWidth() * scale;
    const float h = ink.getHeight() * scale;
    const float x = target.getX() + (target.getWidth() - w) * 0.5f
                    - ink.getX() * scale;
    const float y = target.getY() + (target.getHeight() - h) * 0.5f
                    - ink.getY() * scale;

    juce::Graphics::ScopedSaveState saved (g);
    g.addTransform (juce::AffineTransform::scale (scale).translated (x, y));
    draw (g, wordmarkColour, highlightColour);
}
} // namespace schlagui
