#pragma once

#include <JuceHeader.h>
#include <array>
#include <atomic>
#include <functional>
#include <memory>
#include <string>
#include <vector>
#include "Audio/AssignManager.h"
#include "Audio/RigState.h"

namespace worship
{

struct SceneRemoteMeta
{
    juce::String name     { "Scene" };
    juce::String colorHex { "#38BDF8" };
};

struct RemoteCommand
{
    juce::String action; // "preset", "select_bank", "select_patch", "select_scene", "toggle", "tap", "param"
    juce::String id;     // target key
    int          index { 0 };
    float        value { 0.0f };
};

/**
 * Lightweight Zero-Dependency Mobile Wi-Fi Web Remote ("PokéNav / Communicator" Touch UI).
 *
 * - Runs on a dedicated low-priority background juce::Thread using juce::StreamingSocket.
 * - Strictly isolated from the real-time audio thread!
 * - Listens on port 8080 (automatic fallback to 8081) bound to 0.0.0.0.
 * - Routes:
 *     GET  /           -> Self-contained High-Bit Pixel Art Touch UI
 *     GET  /api/state  -> Live JSON rig snapshot (polled ~3 Hz by phone)
 *     POST /api/cmd    -> Dispatches commands safely onto JUCE MessageManager::callAsync
 */
class WebRemoteServer final : private juce::Thread
{
public:
    WebRemoteServer(RigState& rigState,
                    std::function<void(const RemoteCommand&)> onCommandOnMessageThread);
    ~WebRemoteServer() override;

    bool startServer(int preferredPort = 8080);
    void stopServer();

    bool         isRunning() const noexcept  { return running.load(std::memory_order_relaxed); }
    int          getBoundPort() const noexcept { return boundPort.load(std::memory_order_relaxed); }
    juce::String getLanIpAddress() const;
    juce::String getRemoteUrl() const;

    /** Called on UI thread whenever presets change or active preset switches. */
    void updatePresetMetadata(const std::vector<juce::String>& presetNames, int activePresetIdx);

    /** Phase 10: Sync Banks, Patches in active Bank, and 8 Gapless Scenes to Mobile Remote. */
    void updateLibraryMetadata(const std::vector<juce::String>& bankNames,
                               int activeBankIdx,
                               const std::vector<juce::String>& patchNames,
                               int activePatchIdx,
                               const std::array<SceneRemoteMeta, 8>& scenes,
                               int activeSceneIdx);

    /** Called on UI thread whenever CTRL macro labels/colors/assign counts change. */
    void updateCtrlMetadata(const std::array<CtrlMacroConfig, AssignManager::kNumCtrlMacros>& macros,
                            const std::array<int, AssignManager::kNumCtrlMacros>& assignCounts);

    /** Called on UI thread whenever Tracks/ folder list or loaded track changes. */
    void updateTrackMetadata(const std::vector<juce::String>& trackNames, const juce::String& activeTrackName);

private:
    void run() override;
    void handleClient(std::unique_ptr<juce::StreamingSocket> client);
    juce::String buildStateJson() const;
    static juce::String detectLocalLanIpv4();
    static const std::string& getMobileHtmlPage();

    RigState& state;
    std::function<void(const RemoteCommand&)> commandCallback;

    std::unique_ptr<juce::StreamingSocket> listenSocket;
    std::atomic<bool> running        { false };
    std::atomic<int>  boundPort      { 0 };
    std::atomic<int>  activeRequests { 0 };
    static constexpr int    kMaxConcurrentRequests = 4;
    static constexpr double kClientTimeoutMs       = 1500.0;
    static constexpr size_t kMaxRequestBytes       = 16384;

    // Shared ONLY between UI message thread and background HTTP thread (NEVER audio thread!)
    mutable juce::CriticalSection metaLock;
    std::vector<juce::String>     cachedBankNames;
    int                           cachedActiveBank   { 0 };
    std::vector<juce::String>     cachedPresetNames;
    int                           cachedActivePreset { 0 };
    std::array<SceneRemoteMeta, 8> cachedScenes {};
    int                           cachedActiveScene  { 0 };
    std::array<CtrlMacroConfig, AssignManager::kNumCtrlMacros> cachedCtrlMacros { AssignManager::makeDefaultCtrlMacros() };
    std::array<int, AssignManager::kNumCtrlMacros>             cachedCtrlCounts { 0, 0, 0, 0 };
    std::vector<juce::String>     cachedTrackNames;
    juce::String                  cachedActiveTrackName { "No Track Loaded" };
    juce::String                  cachedLanIp { "127.0.0.1" };
};

} // namespace worship
