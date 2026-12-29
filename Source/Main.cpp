#include <JuceHeader.h>
#include "BinaryData.h"
#include "MainComponent.h"
#include "UI/CorpsThemeManager.h"
#include "Audio/AssetLibraryManager.h"

namespace worship
{

class WorshipRigApplication final : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override    { return "Rig Dos Lanterna"; }
    const juce::String getApplicationVersion() override { return JUCE_APPLICATION_VERSION_STRING; }
    bool moreThanOneInstanceAllowed() override          { return false; }

    void initialise(const juce::String& args) override
    {
        if (args.trim() == "--sync-icon")
        {
            const auto session = AssetLibrary::loadLastSession();
            CorpsVisualConfig cfg;
            cfg.themeCorps = CorpsThemeManager::corpsFromSlug(session.corpsThemeId);
            cfg.customIconCorps = CorpsThemeManager::corpsFromSlug(session.customIconCorpsId);
            cfg.iconShape = CorpsThemeManager::shapeFromSlug(session.iconShape);
            cfg.syncIconWithTheme = session.syncIconWithTheme;
            setApplicationReturnValue(session.valid && CorpsThemeManager::instance().syncExecutableIcon(cfg) ? 0 : 1);
            quit();
            return;
        }
        if (args.trim() == "--export-icons")
        {
            juce::File file;
            for (int i = 0; i < CorpsThemeManager::kNumCorps; ++i)
                for (auto shape : { CorpsIconShape::Lantern, CorpsIconShape::Ring })
                    if (!CorpsThemeManager::instance().exportShortcutIco(static_cast<CorpsId>(i), shape, file))
                        setApplicationReturnValue(1);
            quit();
            return;
        }

        mainWindow = std::make_unique<MainWindow>("Rig Dos Lanterna");
    }

    void shutdown() override
    {
        if (!mainWindow) return;
        const auto config = CorpsThemeManager::instance().getVisualConfig();
        mainWindow.reset();
        CorpsThemeManager::instance().syncExecutableIcon(config);
    }

    void systemRequestedQuit() override
    {
        quit();
    }

    void anotherInstanceStarted(const juce::String&) override {}

private:
    // Keep the editor's minimum layout usable on small or high-DPI desktops.
    class EditorHost final : public juce::Component
    {
    public:
        EditorHost() { addAndMakeVisible(editor); }

        void resized() override
        {
            if (getLocalBounds().isEmpty()) return;
            const float scale = juce::jmin(1.0f, getWidth() / 1100.0f, getHeight() / 680.0f);
            editor.setTransform(juce::AffineTransform::scale(scale));
            editor.setBounds(0, 0, juce::roundToInt(getWidth() / scale),
                                   juce::roundToInt(getHeight() / scale));
        }

    private:
        MainComponent editor;
    };

    class MainWindow final : public juce::DocumentWindow
    {
    public:
        explicit MainWindow(const juce::String& name)
            : DocumentWindow(name,
                             juce::Colour(0xFF101317),
                             DocumentWindow::allButtons)
        {
            setUsingNativeTitleBar(true);

            // Initial fallback icon before MainComponent restores user's chosen Corps & Lantern/Ring shape
            if constexpr (BinaryData::lantern_icon_256_pngSize > 0)
            {
                const auto iconImg = juce::ImageCache::getFromMemory(
                    BinaryData::lantern_icon_256_png,
                    static_cast<int>(BinaryData::lantern_icon_256_pngSize));
                if (iconImg.isValid())
                    setIcon(iconImg);
            }

            setContentOwned(new EditorHost(), false);
            setResizable(true, true);
            const auto& displays = juce::Desktop::getInstance().getDisplays();
            const auto* display = displays.getDisplayForPoint(juce::Desktop::getMousePosition());
            const auto area = display ? display->userArea : juce::Rectangle<int>(1480, 916);
            // Leave room for the native title bar when restoring from maximised.
            const int w = juce::jlimit(1, 1480, area.getWidth() * 9 / 10);
            const int h = juce::jlimit(1, 916, area.getHeight() * 9 / 10);
            setResizeLimits(juce::jmin(640, w), juce::jmin(400, h), 32768, 32768);
            setBounds(area.withSizeKeepingCentre(w, h));
            // With a native Windows title bar JUCE uses SW_SHOWMAXIMIZED.
            setFullScreen(true);
            setVisible(true);

            // Apply restored Corps / Lantern-or-Ring icon to native Win32 HWND + Taskbar immediately
            CorpsThemeManager::instance().applyWindowAndTaskbarIcon(this);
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
