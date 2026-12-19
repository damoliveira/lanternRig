#include <JuceHeader.h>
#include "BinaryData.h"
#include "MainComponent.h"

namespace worship
{

class WorshipRigApplication final : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override    { return JUCE_APPLICATION_NAME_STRING; }
    const juce::String getApplicationVersion() override { return JUCE_APPLICATION_VERSION_STRING; }
    bool moreThanOneInstanceAllowed() override          { return false; }

    void initialise(const juce::String&) override
    {
        mainWindow = std::make_unique<MainWindow>(getApplicationName());
    }

    void shutdown() override
    {
        mainWindow.reset();
    }

    void systemRequestedQuit() override
    {
        quit();
    }

    void anotherInstanceStarted(const juce::String&) override {}

private:
    class MainWindow final : public juce::DocumentWindow
    {
    public:
        explicit MainWindow(const juce::String& name)
            : DocumentWindow(name,
                             juce::Colour(0xFF08110E),
                             DocumentWindow::allButtons)
        {
            setUsingNativeTitleBar(true);

            // Bind high-resolution Emerald Lantern Shield icon for Taskbar, Title Bar & Alt+Tab
            if constexpr (BinaryData::lantern_icon_256_pngSize > 0)
            {
                const auto iconImg = juce::ImageCache::getFromMemory(
                    BinaryData::lantern_icon_256_png,
                    static_cast<int>(BinaryData::lantern_icon_256_pngSize));
                if (iconImg.isValid())
                    setIcon(iconImg);
            }

            setContentOwned(new MainComponent(), true);

            setResizable(true, true);
            setResizeLimits(1100, 680, 3840, 2160);
            centreWithSize(getWidth(), getHeight());
            setVisible(true);
        }

        void closeButtonPressed() override
        {
            juce::JUCEApplication::getInstance()->systemRequestedQuit();
        }

    private:
        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MainWindow)
    };

    std::unique_ptr<MainWindow> mainWindow;
};

} // namespace worship

START_JUCE_APPLICATION(worship::WorshipRigApplication)
