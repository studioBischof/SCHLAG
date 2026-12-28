// SCHLAG visual mockup - standalone JUCE app.
//
// Pure visual prototype: no sound engine. It hosts the shared editor component
// (src/ui/SchlagEditorComponent) in a standalone JUCEApplication. The
// parameters come from the shared APVTS layout (SchlagParameters); the
// controls are live but do not drive any DSP.

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <memory>

#include "DesignTokens.h"
#include "KlangLookAndFeel.h"
#include "KlangTheme.h"
#include "PluginLookAndFeel.h"
#include "UiFont.h"
#include "UiTheme.h"
#include "ui/PolyWidgets.h"
#include "SchlagParameters.h"
#include "ui/SchlagEditorComponent.h"
#include "ui/SchlagLayout.h"
#include "ui/Snapshot.h"

namespace
{
using namespace juce;
using namespace klangtheme;
using namespace polyui;
using namespace schlagui;

// ---------------------------------------------------------------------------
// Minimal AudioProcessor so the real KLANG controls (APVTS-bound) can be used.
// ---------------------------------------------------------------------------
class MockProcessor : public AudioProcessor
{
public:
    AudioProcessorValueTreeState apvts;

    MockProcessor()
        : AudioProcessor(BusesProperties().withOutput(
              "Output", AudioChannelSet::stereo(), true)),
          apvts(*this, nullptr, "PARAMETERS", schlag::createParameterLayout())
    {
    }

    const String getName() const override { return "SCHLAG Mockup"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const String getProgramName(int) override { return {}; }
    void changeProgramName(int, const String&) override {}
    void prepareToPlay(double, int) override {}
    void releaseResources() override {}
    void processBlock(AudioBuffer<float>& buffer, MidiBuffer&) override
    {
        buffer.clear();
    }
    bool hasEditor() const override { return false; }
    AudioProcessorEditor* createEditor() override { return nullptr; }
    void getStateInformation(MemoryBlock&) override {}
    void setStateInformation(const void*, int) override {}
};

// ---------------------------------------------------------------------------
// Scaled canvas + window
// ---------------------------------------------------------------------------
class MockupCanvas : public Component
{
public:
    explicit MockupCanvas(int initialTheme = polytheme::themeMidDark)
        : content(processor.apvts, initialTheme)
    {
        addAndMakeVisible(content);
    }

    void paint(Graphics& g) override
    {
        g.fillAll(color::bg::saturnBlack);
    }

    void resized() override
    {
        const float scale = jmax(
            0.01f, jmin((float) getWidth() / (float) kEditorW,
                        (float) getHeight() / (float) kEditorH));
        const float offsetX = ((float) getWidth() - (float) kEditorW * scale) * 0.5f;
        const float offsetY = ((float) getHeight() - (float) kEditorH * scale) * 0.5f;
        content.setTransform(AffineTransform::scale(scale).translated(offsetX, offsetY));
    }

    MockProcessor processor;
    SchlagEditorComponent content;
};

class MockupWindow : public DocumentWindow
{
public:
    explicit MockupWindow(int initialTheme = polytheme::themeMidDark)
        : DocumentWindow("SCHLAG Mockup", color::bg::saturnBlack,
                         DocumentWindow::closeButton)
    {
        setUsingNativeTitleBar(true);
        setContentOwned(new MockupCanvas(initialTheme), true);
        setResizable(true, false);
        setResizeLimits(555, 522, 1480, 1392);
        centreWithSize(kEditorW, kEditorH);
        setVisible(true);
    }

    void closeButtonPressed() override
    {
        JUCEApplication::getInstance()->systemRequestedQuit();
    }
};

class MockupApplication : public JUCEApplication
{
public:
    const String getApplicationName() override { return "SCHLAG Mockup"; }
   #if defined (SCHLAG_VERSION_STRING)
    const String getApplicationVersion() override { return SCHLAG_VERSION_STRING; }
   #else
    const String getApplicationVersion() override { return "1.1.3"; }
   #endif
    bool moreThanOneInstanceAllowed() override { return true; }

    void initialise(const String& commandLine) override
    {
        const auto args = StringArray::fromTokens(commandLine, true);
        const int snapIndex = args.indexOf("--snapshot");

        if (snapIndex >= 0)
        {
            const String prefix = snapIndex + 1 < args.size()
                                      ? args[snapIndex + 1]
                                      : String("schlag_mockup");

            MockProcessor processor;
            SchlagEditorComponent component(processor.apvts);
            component.setSize(kEditorW, kEditorH);
            writeSnapshots(component, prefix);

            quit();
            return;
        }

        // Default theme is Mid-Dark; --dark / --paper force the other slots.
        window = std::make_unique<MockupWindow>(
            args.contains("--paper") ? polytheme::themePaper
                                     : (args.contains("--dark") ? polytheme::themeDark
                                                                : polytheme::themeMidDark));
    }

    void shutdown() override { window = nullptr; }
    void systemRequestedQuit() override { quit(); }
    void anotherInstanceStarted(const String&) override {}

private:
    std::unique_ptr<MockupWindow> window;
};

} // namespace

START_JUCE_APPLICATION(MockupApplication)
