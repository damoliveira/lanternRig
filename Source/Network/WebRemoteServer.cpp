#include "Network/WebRemoteServer.h"
#include "BinaryData.h"
#include "DSP/TransposeSection.h"
#include "DSP/WorshipPadSynth.h"
#include <algorithm>
#include <cstring>

#if JUCE_WINDOWS
    #include <winsock2.h>
    #include <ws2tcpip.h>
    #include <iphlpapi.h>
#endif

namespace worship
{

WebRemoteServer::WebRemoteServer(RigState& rigState,
                                 std::function<void(const RemoteCommand&)> onCommandOnMessageThread)
    : juce::Thread("LanternRigWebRemote"),
      state(rigState),
      commandCallback(std::move(onCommandOnMessageThread))
{
    cachedLanIp = detectLocalLanIpv4();
}

WebRemoteServer::~WebRemoteServer()
{
    stopServer();
}

bool WebRemoteServer::startServer(int preferredPort)
{
    if (running.load(std::memory_order_relaxed))
        return true;

    cachedLanIp = detectLocalLanIpv4();

    auto sock = std::make_unique<juce::StreamingSocket>();
    int chosenPort = 0;

    if (sock->createListener(preferredPort, "0.0.0.0"))
        chosenPort = preferredPort;
    else if (sock->createListener(preferredPort + 1, "0.0.0.0"))
        chosenPort = preferredPort + 1;
    else
        return false;

    listenSocket = std::move(sock);
    boundPort.store(chosenPort, std::memory_order_relaxed);
    running.store(true, std::memory_order_release);

    startThread(juce::Thread::Priority::background);
    return true;
}

void WebRemoteServer::stopServer()
{
    running.store(false, std::memory_order_release);
    signalThreadShouldExit();

    if (listenSocket != nullptr)
        listenSocket->close();

    stopThread(1000);
    listenSocket.reset();
    boundPort.store(0, std::memory_order_relaxed);
}

juce::String WebRemoteServer::getLanIpAddress() const
{
    const juce::ScopedLock sl(metaLock);
    return cachedLanIp;
}

juce::String WebRemoteServer::getRemoteUrl() const
{
    const int port = boundPort.load(std::memory_order_relaxed);
    if (port <= 0)
        return "OFFLINE";
    return "http://" + getLanIpAddress() + ":" + juce::String(port);
}

void WebRemoteServer::updatePresetMetadata(const std::vector<juce::String>& presetNames, int activePresetIdx)
{
    const juce::ScopedLock sl(metaLock);
    cachedPresetNames  = presetNames;
    cachedActivePreset = activePresetIdx;
}

void WebRemoteServer::updateLibraryMetadata(const std::vector<juce::String>& bankNames,
                                            int activeBankIdx,
                                            const std::vector<juce::String>& patchNames,
                                            int activePatchIdx,
                                            const std::array<SceneRemoteMeta, 8>& scenes,
                                            int activeSceneIdx)
{
    const juce::ScopedLock sl(metaLock);
    cachedBankNames    = bankNames;
    cachedActiveBank   = activeBankIdx;
    cachedPresetNames  = patchNames;
    cachedActivePreset = activePatchIdx;
    cachedScenes       = scenes;
    cachedActiveScene  = std::clamp(activeSceneIdx, 0, 7);
}

void WebRemoteServer::updateCtrlMetadata(const std::array<CtrlMacroConfig, AssignManager::kNumCtrlMacros>& macros,
                                         const std::array<int, AssignManager::kNumCtrlMacros>& assignCounts)
{
    const juce::ScopedLock sl(metaLock);
    cachedCtrlMacros = macros;
    cachedCtrlCounts = assignCounts;
}

void WebRemoteServer::updateTrackMetadata(const std::vector<juce::String>& trackNames, const juce::String& activeTrackName)
{
    const juce::ScopedLock sl(metaLock);
    cachedTrackNames      = trackNames;
    cachedActiveTrackName = activeTrackName;
}

juce::String WebRemoteServer::detectLocalLanIpv4()
{
#if JUCE_WINDOWS
    ULONG bufSize = 16384;
    std::vector<uint8_t> buffer(bufSize);
    auto* adapters = reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buffer.data());

    ULONG ret = GetAdaptersAddresses(AF_INET,
                                     GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER,
                                     nullptr, adapters, &bufSize);
    if (ret == ERROR_BUFFER_OVERFLOW)
    {
        buffer.resize(bufSize);
        adapters = reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buffer.data());
        ret = GetAdaptersAddresses(AF_INET,
                                   GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER,
                                   nullptr, adapters, &bufSize);
    }

    juce::String bestIp;
    int bestScore = -1;

    if (ret == NO_ERROR)
    {
        for (auto* a = adapters; a != nullptr; a = a->Next)
        {
            if (a->OperStatus != IfOperStatusUp)
                continue;
            if (a->IfType == IF_TYPE_SOFTWARE_LOOPBACK)
                continue;

            const juce::String desc = juce::String(a->Description != nullptr ? a->Description : L"").toLowerCase();
            const juce::String name = juce::String(a->FriendlyName != nullptr ? a->FriendlyName : L"").toLowerCase();
            const bool isVirtual = desc.contains("virtual") || desc.contains("vmware")
                                || desc.contains("hyper-v") || desc.contains("wsl")
                                || desc.contains("loopback") || desc.contains("tap-")
                                || name.contains("vethernet") || name.contains("wsl");

            for (auto* u = a->FirstUnicastAddress; u != nullptr; u = u->Next)
            {
                if (u->Address.lpSockaddr == nullptr || u->Address.lpSockaddr->sa_family != AF_INET)
                    continue;

                auto* sin = reinterpret_cast<sockaddr_in*>(u->Address.lpSockaddr);
                char ipStr[INET_ADDRSTRLEN] {};
                if (inet_ntop(AF_INET, &sin->sin_addr, ipStr, sizeof(ipStr)) == nullptr)
                    continue;

                const juce::String ip(ipStr);
                if (ip.startsWith("127.") || ip.startsWith("169.254."))
                    continue;

                int score = 10;
                if (a->IfType == IF_TYPE_IEEE80211)       score += 60; // Prefer Wi-Fi!
                else if (a->IfType == IF_TYPE_ETHERNET_CSMACD) score += 40;
                if (ip.startsWith("192.168."))            score += 25;
                else if (ip.startsWith("10."))            score += 20;
                else if (ip.startsWith("172."))           score += 15;
                if (isVirtual)                            score -= 50;

                if (score > bestScore)
                {
                    bestScore = score;
                    bestIp    = ip;
                }
            }
        }
    }

    if (bestIp.isNotEmpty())
        return bestIp;
#endif

    // Cross-platform fallback via JUCE
    for (const auto& addr : juce::IPAddress::getAllAddresses(false))
    {
        const auto s = addr.toString();
        if (!s.startsWith("127.") && !s.startsWith("169.254."))
            return s;
    }
    return "127.0.0.1";
}

void WebRemoteServer::run()
{
    while (!threadShouldExit() && listenSocket != nullptr)
    {
        // Strict non-spinning poll (blocks cleanly up to 100 ms in OS kernel while checking exit)
        const int ready = listenSocket->waitUntilReady(true, 100);
        if (threadShouldExit() || ready <= 0)
            continue;

        std::unique_ptr<juce::StreamingSocket> client(listenSocket->waitForNextConnection());
        if (client != nullptr && !threadShouldExit())
            handleClient(std::move(client));
    }
}

void WebRemoteServer::handleClient(std::unique_ptr<juce::StreamingSocket> client)
{
    if (client == nullptr)
        return;

    struct ActiveGuard
    {
        std::atomic<int>& counter;
        ~ActiveGuard() noexcept { counter.fetch_sub(1, std::memory_order_acq_rel); }
    };
    const int currentActive = activeRequests.fetch_add(1, std::memory_order_acq_rel) + 1;
    ActiveGuard guard { activeRequests };

    const double deadlineMs = juce::Time::getMillisecondCounterHiRes() + kClientTimeoutMs;
    auto remainingMs = [deadlineMs]() noexcept -> int
    {
        return std::max(0, static_cast<int>(deadlineMs - juce::Time::getMillisecondCounterHiRes()));
    };

    auto sendResponse = [&](const char* statusLine, const char* contentType, const std::string& body)
    {
        std::string resp;
        resp.reserve(body.size() + 256);
        resp += "HTTP/1.1 ";
        resp += statusLine;
        resp += "\r\nContent-Type: ";
        resp += contentType;
        resp += "\r\nContent-Length: ";
        resp += std::to_string(body.size());
        resp += "\r\nCache-Control: no-store\r\nAccess-Control-Allow-Origin: *\r\nConnection: close\r\n\r\n";
        resp += body;

        size_t sent = 0;
        while (sent < resp.size() && !threadShouldExit())
        {
            const int rem = remainingMs();
            if (rem <= 0 || client->waitUntilReady(false, std::min(rem, 400)) <= 0)
                break;
            const int w = client->write(resp.data() + sent, static_cast<int>(resp.size() - sent));
            if (w <= 0)
                break;
            sent += static_cast<size_t>(w);
        }
    };

    if (currentActive > kMaxConcurrentRequests)
    {
        sendResponse("503 Service Unavailable", "text/plain", "Too many concurrent requests");
        return;
    }

    const int initWait = std::min(remainingMs(), 600);
    if (initWait <= 0 || client->waitUntilReady(true, initWait) <= 0)
        return;

    std::string raw;
    raw.reserve(2048);
    char chunk[1024];

    // Read HTTP request header + optional small JSON body within strict 1500 ms deadline & 16 KB cap
    int contentLength = 0;
    size_t headerEndPos = std::string::npos;

    for (int tries = 0; tries < 16 && !threadShouldExit(); ++tries)
    {
        const int rem = remainingMs();
        if (rem <= 0)
            return;

        const int got = client->read(chunk, sizeof(chunk), false);
        if (got <= 0)
            break;
        if (raw.size() + static_cast<size_t>(got) > kMaxRequestBytes)
        {
            sendResponse("413 Payload Too Large", "text/plain", "Request exceeds 16 KB limit");
            return;
        }
        raw.append(chunk, static_cast<size_t>(got));

        if (headerEndPos == std::string::npos)
        {
            headerEndPos = raw.find("\r\n\r\n");
            if (headerEndPos != std::string::npos)
            {
                const juce::String hdr(raw.substr(0, headerEndPos));
                const auto lines = juce::StringArray::fromLines(hdr);
                for (const auto& line : lines)
                {
                    if (line.startsWithIgnoreCase("Content-Length:"))
                    {
                        contentLength = line.fromFirstOccurrenceOf(":", false, false).trim().getIntValue();
                        if (contentLength < 0 || static_cast<size_t>(contentLength) > kMaxRequestBytes)
                        {
                            sendResponse("413 Payload Too Large", "text/plain", "Payload exceeds 16 KB limit");
                            return;
                        }
                    }
                    else if (line.startsWithIgnoreCase("Expect:") && line.containsIgnoreCase("100-continue"))
                    {
                        if (client->waitUntilReady(false, std::min(remainingMs(), 150)) > 0)
                            client->write("HTTP/1.1 100 Continue\r\n\r\n", 25);
                    }
                }
            }
        }

        if (headerEndPos != std::string::npos)
        {
            const size_t bodyHave = raw.size() - (headerEndPos + 4);
            if (static_cast<int>(bodyHave) >= contentLength)
                break;
        }

        const int nextWait = std::min(remainingMs(), 80);
        if (nextWait <= 0 || client->waitUntilReady(true, nextWait) <= 0)
            break;
    }

    if (raw.empty())
        return;

    const size_t lineEnd = raw.find("\r\n");
    const juce::String reqLine(lineEnd != std::string::npos ? raw.substr(0, lineEnd) : raw);
    const auto tokens = juce::StringArray::fromTokens(reqLine, " ", "");
    if (tokens.size() < 2)
        return;

    const auto method = tokens[0];
    const auto path   = tokens[1].upToFirstOccurrenceOf("?", false, false);

    if (method == "OPTIONS")
    {
        sendResponse("204 No Content", "text/plain", "");
        return;
    }

    if (method == "GET" && (path == "/" || path == "/index.html"))
    {
        sendResponse("200 OK", "text/html; charset=utf-8", getMobileHtmlPage());
        return;
    }

    if (method == "GET" && (path == "/favicon.png" || path == "/favicon.ico"))
    {
        static const std::string kIconBytes(
            reinterpret_cast<const char*>(BinaryData::lantern_icon_64_png),
            static_cast<size_t>(BinaryData::lantern_icon_64_pngSize));
        sendResponse("200 OK", "image/png", kIconBytes);
        return;
    }

    if (method == "GET" && path == "/api/state")
    {
        sendResponse("200 OK", "application/json; charset=utf-8", buildStateJson().toStdString());
        return;
    }

    if (method == "POST" && path == "/api/cmd")
    {
        const std::string bodyStr = (headerEndPos != std::string::npos && raw.size() > headerEndPos + 4)
            ? raw.substr(headerEndPos + 4)
            : std::string();

        const auto parsed = juce::JSON::parse(juce::String::fromUTF8(bodyStr.c_str(), static_cast<int>(bodyStr.size())));
        if (auto* obj = parsed.getDynamicObject())
        {
            RemoteCommand cmd;
            // Support both {"cmd":"trigger_ctrl","index":0..3} and {"action":"..."}
            if (obj->hasProperty("cmd"))
                cmd.action = obj->getProperty("cmd").toString();
            else
                cmd.action = obj->getProperty("action").toString();
            cmd.id     = obj->getProperty("id").toString();
            cmd.index  = static_cast<int>(obj->getProperty("index"));
            cmd.value  = static_cast<float>(obj->getProperty("value"));

            if (commandCallback)
            {
                auto cb = commandCallback;
                juce::MessageManager::callAsync([cb, cmd] { cb(cmd); });
            }
            sendResponse("200 OK", "application/json; charset=utf-8", "{\"ok\":true}");
            return;
        }
        sendResponse("400 Bad Request", "application/json; charset=utf-8", "{\"ok\":false}");
        return;
    }

    sendResponse("404 Not Found", "text/plain", "Not Found");
}

juce::String WebRemoteServer::buildStateJson() const
{
    auto* root = new juce::DynamicObject();

    {
        const juce::ScopedLock sl(metaLock);
        root->setProperty("activeBank", cachedActiveBank);
        juce::Array<juce::var> bNames;
        for (const auto& bn : cachedBankNames)
            bNames.add(bn);
        root->setProperty("banks", bNames);

        root->setProperty("activePreset", cachedActivePreset);
        juce::Array<juce::var> names;
        for (const auto& n : cachedPresetNames)
            names.add(n);
        root->setProperty("presets", names);

        root->setProperty("activeScene", cachedActiveScene);
        juce::Array<juce::var> scArr;
        for (int i = 0; i < 8; ++i)
        {
            auto* sObj = new juce::DynamicObject();
            sObj->setProperty("index", i);
            sObj->setProperty("name",  cachedScenes[static_cast<size_t>(i)].name);
            sObj->setProperty("color", cachedScenes[static_cast<size_t>(i)].colorHex);
            scArr.add(juce::var(sObj));
        }
        root->setProperty("scenes", scArr);

        juce::Array<juce::var> ctrls;
        for (int i = 0; i < AssignManager::kNumCtrlMacros; ++i)
        {
            const auto& m = cachedCtrlMacros[static_cast<size_t>(i)];
            auto* cObj = new juce::DynamicObject();
            cObj->setProperty("label",       m.label);
            cObj->setProperty("color",       "#" + AssignManager::getCtrlColour(m.color).toDisplayString(false));
            cObj->setProperty("active",      state.ctrlActive[i].load(std::memory_order_relaxed));
            cObj->setProperty("assignCount", cachedCtrlCounts[static_cast<size_t>(i)]);
            ctrls.add(juce::var(cObj));
        }
        root->setProperty("ctrlMacros", ctrls);

        juce::Array<juce::var> tNames;
        for (const auto& tn : cachedTrackNames)
            tNames.add(tn);
        root->setProperty("tracks", tNames);
        root->setProperty("activeTrack", cachedActiveTrackName);
    }

    root->setProperty("soloBoostDb", std::round(state.soloBoostDb.load(std::memory_order_relaxed) * 10.0f) / 10.0f);

    root->setProperty("bpm",         juce::roundToInt(state.bpm.load(std::memory_order_relaxed)));
    root->setProperty("cpu",         std::round(state.cpuLoadPercent.load(std::memory_order_relaxed) * 10.0f) / 10.0f);
    root->setProperty("cpuPeak",     std::round(state.cpuPeakPercent.load(std::memory_order_relaxed) * 10.0f) / 10.0f);
    root->setProperty("xruns",       static_cast<int>(state.xrunCount.load(std::memory_order_relaxed)));
    root->setProperty("ramMb",       std::round(state.processRamMb.load(std::memory_order_relaxed) * 10.0f) / 10.0f);
    root->setProperty("qualityMode", state.audioQualityMode.load(std::memory_order_relaxed));
    root->setProperty("overload",    state.dspOverloadActive.load(std::memory_order_relaxed)
                                  || state.autoProtectTripped.load(std::memory_order_relaxed));
    root->setProperty("activeMask",  static_cast<int>(state.activeModuleMask.load(std::memory_order_relaxed)));
    root->setProperty("driverLatMs", std::round(state.driverLatencyMs.load(std::memory_order_relaxed) * 10.0f) / 10.0f);
    root->setProperty("dspLatMs",    std::round(state.dspLatencyMs.load(std::memory_order_relaxed) * 10.0f) / 10.0f);
    root->setProperty("latMs",       std::round(state.latencyMs.load(std::memory_order_relaxed) * 10.0f) / 10.0f);

    const int trSemi = state.transposeSemitones.load(std::memory_order_relaxed);
    root->setProperty("transpose",      trSemi);
    root->setProperty("transposeBadge", TransposeSection::formatSemitoneBadge(trSemi));
    root->setProperty("comp",           state.compEnabled.load(std::memory_order_relaxed));
    root->setProperty("mod",            state.modEnabled.load(std::memory_order_relaxed));

    root->setProperty("pog",        state.pogEnabled.load(std::memory_order_relaxed));
    root->setProperty("whammy",     state.whammyEnabled.load(std::memory_order_relaxed));
    root->setProperty("wah",        state.wahEnabled.load(std::memory_order_relaxed) || state.wahAutoEngagedLive.load(std::memory_order_relaxed));
    root->setProperty("ts8",        state.ts8Enabled.load(std::memory_order_relaxed));
    root->setProperty("bb",         state.bbEnabled.load(std::memory_order_relaxed));
    root->setProperty("swap",       state.driveOrderBbFirst.load(std::memory_order_relaxed));
    root->setProperty("amp",        state.ampEnabled.load(std::memory_order_relaxed));
    root->setProperty("ampB",       state.ampBEnabled.load(std::memory_order_relaxed));
    root->setProperty("dualAmp",    (state.activeModuleMask.load(std::memory_order_relaxed) & ActiveModuleBit::AmpB) != 0u);
    root->setProperty("cab",        state.cabEnabled.load(std::memory_order_relaxed));
    root->setProperty("delay",      state.delayEnabled.load(std::memory_order_relaxed));
    root->setProperty("reverb",     state.reverbEnabled.load(std::memory_order_relaxed));
    root->setProperty("freeze",     state.reverbFreeze.load(std::memory_order_relaxed));
    root->setProperty("tuner",      state.tunerEnabled.load(std::memory_order_relaxed));

    const int padKeyIdx = std::clamp(state.padKey.load(std::memory_order_relaxed), 0, 11);
    root->setProperty("padEnabled", state.padEnabled.load(std::memory_order_relaxed));
    root->setProperty("padKey",     padKeyIdx);
    root->setProperty("padKeyName", juce::String(WorshipPadSynth::getKeyName(padKeyIdx)));
    root->setProperty("padLevelDb", std::round(state.padLevelDb.load(std::memory_order_relaxed) * 10.0f) / 10.0f);
    root->setProperty("padTone",    state.padTone.load(std::memory_order_relaxed));
    root->setProperty("padShimmer", state.padShimmer.load(std::memory_order_relaxed));

    root->setProperty("globalEqProfile", state.globalEqProfile.load(std::memory_order_relaxed));
    root->setProperty("globalEqBypass",  state.globalEqBypass.load(std::memory_order_relaxed));
    root->setProperty("textSizeMode",    state.textSizeMode.load(std::memory_order_relaxed));

    // Phase 8B: Studio & Practice Suite (Looper, Backing Track, Metronome)
    root->setProperty("looperState",     state.looperState.load(std::memory_order_relaxed));
    root->setProperty("looperPost",      state.looperPostMode.load(std::memory_order_relaxed));
    root->setProperty("looperSync",      state.looperSyncToClick.load(std::memory_order_relaxed));
    root->setProperty("looperLevelDb",   std::round(state.looperLevelDb.load(std::memory_order_relaxed) * 10.0f) / 10.0f);
    root->setProperty("looperLenSec",    std::round(state.looperLengthSec.load(std::memory_order_relaxed) * 10.0f) / 10.0f);
    root->setProperty("looperPosSec",    std::round(state.looperPosSec.load(std::memory_order_relaxed) * 10.0f) / 10.0f);
    root->setProperty("looperCanUndo",   state.looperCanUndo.load(std::memory_order_relaxed));

    root->setProperty("trackLoaded",     state.trackLoaded.load(std::memory_order_relaxed));
    root->setProperty("trackPlaying",    state.trackPlaying.load(std::memory_order_relaxed));
    root->setProperty("trackSpeed",      std::round(state.trackSpeed.load(std::memory_order_relaxed) * 100.0f));
    root->setProperty("trackPitch",      state.trackPitchSemitones.load(std::memory_order_relaxed));
    root->setProperty("trackVolDb",      std::round(state.trackVolumeDb.load(std::memory_order_relaxed) * 10.0f) / 10.0f);
    root->setProperty("trackLoopAB",     state.trackLoopAB.load(std::memory_order_relaxed));
    root->setProperty("trackPosSec",     std::round(state.trackPosSec.load(std::memory_order_relaxed)));
    root->setProperty("trackDurSec",     std::round(state.trackDurationSec.load(std::memory_order_relaxed)));

    root->setProperty("metroOn",         state.metroEnabled.load(std::memory_order_relaxed));
    root->setProperty("metroTimeSig",    state.metroTimeSig.load(std::memory_order_relaxed));
    root->setProperty("metroVolDb",      std::round(state.metroVolumeDb.load(std::memory_order_relaxed) * 10.0f) / 10.0f);
    root->setProperty("metroSwing",      juce::roundToInt(state.metroSwingPercent.load(std::memory_order_relaxed)));
    root->setProperty("metroBeat",       state.metroCurrentBeat.load(std::memory_order_relaxed));

    root->setProperty("masterDb",     state.masterVolumeDb.load(std::memory_order_relaxed));
    root->setProperty("worstBlockMs", std::round(state.worstBlockMs.load(std::memory_order_relaxed) * 100.0f) / 100.0f);
    root->setProperty("budgetMs",     std::round(state.audioBudgetMs.load(std::memory_order_relaxed) * 100.0f) / 100.0f);
    root->setProperty("bufferSize",   state.bufferSize.load(std::memory_order_relaxed));
    root->setProperty("delayMix",   state.delayMix.load(std::memory_order_relaxed));
    root->setProperty("reverbMix",  state.reverbMix.load(std::memory_order_relaxed));
    root->setProperty("shimmer",    state.reverbShimmer.load(std::memory_order_relaxed));
    root->setProperty("treadle",    state.whammyPosition.load(std::memory_order_relaxed));
    root->setProperty("wahPos",     state.wahPosition.load(std::memory_order_relaxed));

    return juce::JSON::toString(juce::var(root), true);
}

const std::string& WebRemoteServer::getMobileHtmlPage()
{
    static const std::string kHtml = std::string(R"HTML(<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8"/>
<meta name="viewport" content="width=device-width,initial-scale=1,maximum-scale=1,user-scalable=no"/>
<title>LanternRig — Power Ring Remote</title>
<link rel="icon" type="image/png" href="/favicon.png"/>
<link rel="apple-touch-icon" href="/favicon.png"/>
<style>
  :root {
    --bg: #08110E; --panel: #101E19; --well: #09130F; --out: #050A08;
    --hi: #1F5A45; --txt: #EAF5EF; --sec: #BCD4C8; --mut: #739183; --gold: #FACC15;
    --em: #22C55E; --mint: #4ADE80; --cyan: #38BDF8; --pog: #A855F7; --red: #EF4444; --ts8: #22C55E;
    --bb: #F59E0B; --amp: #10B981; --cab: #F97316; --del: #14B8A6; --rev: #38BDF8;
  }
  * { box-sizing: border-box; -webkit-tap-highlight-color: transparent; touch-action: manipulation; user-select: none; }
  html, body {
    margin: 0; padding: 0; background: var(--bg); color: var(--txt);
    font-family: 'Atkinson Hyperlegible', -apple-system, BlinkMacSystemFont, 'Segoe UI', Roboto, sans-serif;
    font-weight: 700; letter-spacing: 0.03em; font-variant-numeric: tabular-nums;
    background-image: radial-gradient(#123026 1px, transparent 1px);
    background-size: 16px 16px;
  }
  .wrap { max-width: 580px; margin: 0 auto; padding: 10px 10px 26px; }
  .px {
    background: var(--panel); border: 3px solid var(--out);
    box-shadow: inset 2px 2px 0 var(--hi), inset -2px -2px 0 #060E0B, 3px 3px 0 #030705;
  }
  .hud { display: flex; justify-content: space-between; align-items: center; padding: 10px 12px; margin-bottom: 10px; border-color: var(--em); }
  .brand-row { display: flex; align-items: center; gap: 10px; }
  .ico { width: 38px; height: 38px; image-rendering: pixelated; flex-shrink: 0; }
  .brand { font-size: 20px; letter-spacing: 0.04em; color: var(--mint); text-shadow: 1px 1px 0 var(--out); }
  .sub { font-size: 12px; color: var(--sec); margin-top: 2px; }
  .pill { background: var(--well); border: 2px solid var(--em); padding: 5px 10px; font-size: 15px; color: var(--mint); font-variant-numeric: tabular-nums; }
  .tabs { display: grid; grid-template-columns: repeat(5, 1fr); gap: 5px; margin-bottom: 10px; }
  .util-row { display: grid; grid-template-columns: 1.3fr 1fr; gap: 6px; margin-bottom: 10px; }
  .capo-box { display: grid; grid-template-columns: 42px 1fr 42px; gap: 4px; padding: 4px; align-items: center; }
  .ubtn {
    padding: 10px 6px; font-family: inherit; font-weight: 700; font-size: 15px; letter-spacing: 0.03em;
    color: var(--txt); background: #13261F; border: 2px solid var(--out); cursor: pointer; text-align: center;
  }
  .ubtn:active { transform: translate(1px, 1px); }
  .ubtn.pa { background: #5C2E0B; color: var(--gold); border-color: var(--gold); }
  .ubtn.ph { background: #0E3A2B; color: var(--txt); border-color: var(--em); }
  .key-grid { display: grid; grid-template-columns: repeat(4, 1fr); gap: 8px; margin-bottom: 10px; }
  .kbtn {
    padding: 16px 4px; font-family: inherit; font-weight: 700; font-size: 20px; letter-spacing: 0.03em;
    color: var(--txt); background: #12241D; border: 3px solid var(--out);
    box-shadow: inset 2px 2px 0 #1F5A45, 3px 3px 0 #030705; cursor: pointer; text-align: center;
  }
  .kbtn:active { transform: translate(2px, 2px); }
  .kbtn.on { background: #FBBF24; color: #07120E; border-color: var(--txt); box-shadow: 0 0 12px #FBBF24, 2px 2px 0 #030705; }
  .pad-off-btn { width: 100%; margin-bottom: 10px; padding: 15px; }
  .pad-off-btn.on { background: #5C2E0B; border-color: #FBBF24; color: #FEF08A; }
  .tab {
    padding: 12px 4px; font-size: 15px; text-align: center; cursor: pointer; letter-spacing: 0.03em;
    background: #0F1D18; color: var(--sec); border: 3px solid var(--out);
    box-shadow: inset 2px 2px 0 #1A4234, 2px 2px 0 #030705;
  }
  .tab.active { background: #163B2C; color: var(--mint); box-shadow: inset 0 3px 0 var(--em), 2px 2px 0 #030705; }
  .sec { display: none; }
  .sec.active { display: block; }
  .preset-grid { display: grid; grid-template-columns: 1fr; gap: 8px; }
  .pbtn {
    width: 100%; text-align: left; padding: 15px 14px; font-family: inherit; font-weight: 700;
    font-size: 17px; letter-spacing: 0.03em; color: var(--txt); background: var(--panel); border: 3px solid var(--out);
    box-shadow: inset 2px 2px 0 var(--hi), 3px 3px 0 #030705; cursor: pointer;
    display: flex; justify-content: space-between; align-items: center;
  }
  .pbtn:active { transform: translate(2px, 2px); box-shadow: none; }
  .pbtn.on { background: #14422E; color: var(--mint); border-color: var(--em); }
  .pc { font-size: 13px; color: var(--mint); background: var(--well); padding: 3px 8px; border: 2px solid var(--out); }
  .hero-row { display: grid; grid-template-columns: 1.4fr 1fr; gap: 8px; margin-bottom: 10px; }
  .bigbtn {
    padding: 18px 10px; font-family: inherit; font-weight: 700; font-size: 18px; letter-spacing: 0.03em;
    color: var(--txt); background: #142B22; border: 3px solid var(--out); text-shadow: 1px 1px 0 var(--out);
    box-shadow: inset 2px 2px 0 #24634C, 3px 3px 0 #030705; cursor: pointer; text-align: center;
  }
  .bigbtn:active { transform: translate(2px, 2px); }
  .bigbtn.freeze.on { background: #0284C7; color: var(--txt); border-color: #FDE047; box-shadow: inset 0 0 14px #38BDF8, 3px 3px 0 #030705; }
  .bigbtn.tap { background: #0E3D36; border-color: var(--del); color: #EAF5EF; }
  .bigbtn.tuner.on { background: #15803D; border-color: var(--mint); color: var(--txt); }
  .pad-grid { display: grid; grid-template-columns: repeat(3, 1fr); gap: 8px; margin-bottom: 10px; }
  .pad {
    padding: 15px 6px; font-family: inherit; font-weight: 700; font-size: 15px; letter-spacing: 0.03em;
    color: var(--sec); background: #0E1C17; border: 3px solid var(--out);
    box-shadow: inset 2px 2px 0 #1A3B2E, 3px 3px 0 #030705; cursor: pointer; text-align: center;
  }
  .pad:active { transform: translate(2px, 2px); }
  .pad .led { display: block; width: 12px; height: 12px; margin: 0 auto 7px; border: 2px solid var(--out); background: #12261F; }
  .pad.on { color: var(--txt); background: #153328; border-color: var(--em); text-shadow: 1px 1px 0 var(--out); }
  .pad.on .led { background: var(--c, var(--em)); box-shadow: 0 0 8px var(--c, var(--em)); }
  .ctrl-grid { display: grid; grid-template-columns: repeat(2, 1fr); gap: 8px; margin-bottom: 10px; }
  .cbtn {
    padding: 14px 10px; font-family: inherit; font-weight: 700; font-size: 17px; letter-spacing: 0.03em;
    color: var(--txt); background: #11241D; border: 3px solid var(--out); text-shadow: 1px 1px 0 var(--out);
    box-shadow: inset 2px 2px 0 #1F5A45, 3px 3px 0 #030705; cursor: pointer;
    display: flex; justify-content: space-between; align-items: center;
  }
  .cbtn:active { transform: translate(2px, 2px); }
  .cbtn.on { background: var(--cc, var(--em)); color: #07120E; text-shadow: none; border-color: var(--txt); box-shadow: 0 0 12px var(--cc, var(--em)), 2px 2px 0 #030705; }
  .cbtn .cnt { font-size: 13px; background: rgba(5,10,8,0.85); color: #FACC15; padding: 2px 6px; border: 2px solid var(--out); }
  .scene-grid { display: grid; grid-template-columns: repeat(4, 1fr); gap: 6px; margin-bottom: 10px; }
  .sbtn {
    padding: 11px 4px; font-family: inherit; font-weight: 700; font-size: 14px; letter-spacing: 0.02em;
    color: var(--txt); background: #10211B; border: 3px solid var(--out); text-align: center;
    box-shadow: inset 0 3px 0 var(--sc, var(--em)), 2px 2px 0 #030705; cursor: pointer;
    overflow: hidden; text-overflow: ellipsis; white-space: nowrap;
  }
  .sbtn:active { transform: translate(1px, 1px); }
  .sbtn.on { background: var(--sc, var(--em)); color: #07120E; border-color: var(--txt); box-shadow: 0 0 10px var(--sc, var(--em)), 2px 2px 0 #030705; }
  .bank-sel {
    width: 100%; padding: 12px 10px; margin-bottom: 10px; font-family: inherit; font-weight: 700;
    font-size: 16px; color: var(--mint); background: var(--well); border: 3px solid var(--em);
  }
  .solo-pill { display: none; background: #F59E0B; color: #07120E; border: 2px solid var(--out); padding: 4px 8px; font-size: 14px; margin-right: 6px; }
  .solo-pill.on { display: inline-block; }
  .fcard { padding: 14px; margin-bottom: 10px; }
  .frow { margin-bottom: 16px; }
  .frow:last-child { margin-bottom: 0; }
  .flbl { display: flex; justify-content: space-between; font-size: 16px; margin-bottom: 7px; }
  input[type=range] {
    width: 100%; height: 28px; appearance: none; background: var(--well);
    border: 3px solid var(--out); outline: none;
  }
  input[type=range]::-webkit-slider-thumb {
    appearance: none; width: 26px; height: 26px; background: var(--em);
    border: 3px solid var(--out); cursor: pointer;
  }
</style>
</head>
<body>)HTML") + R"HTML(
<div class="wrap">
  <div class="px hud">
    <div class="brand-row">
      <img class="ico" src="/favicon.png" alt="LanternRig"/>
      <div>
        <div class="brand">LANTERN RIG</div>
        <div class="sub">POWER RING // OA SECTOR 2814</div>
      </div>
    </div>
    <div><span class="solo-pill" id="soloPill">+0.0dB</span><span class="pill" id="sysPill">SYNC...</span></div>
  </div>

  <div class="scene-grid" id="sceneGrid"></div>
  <div class="ctrl-grid" id="ctrlGrid"></div>

  <div class="util-row">
    <div class="px capo-box">
      <button class="ubtn" onclick="cmd({action:'transpose',index:-1})">-</button>
      <button class="ubtn" id="capoBtn" onclick="cmd({action:'transpose',index:0})">CAPO 0</button>
      <button class="ubtn" onclick="cmd({action:'transpose',index:1})">+</button>
    </div>
    <button class="ubtn ph" id="outProfBtn" onclick="cmd({action:'toggle',id:'globalEqProfile'})">OUT: PHONES</button>
  </div>

  <div class="tabs">
    <div class="tab active" onclick="showTab('stomp', this)">STOMPS</div>
    <div class="tab" onclick="showTab('studio', this)">STUDIO</div>
    <div class="tab" onclick="showTab('pads', this)">PADS</div>
    <div class="tab" onclick="showTab('presets', this)">PRESETS</div>
    <div class="tab" onclick="showTab('faders', this)">FADERS</div>
  </div>

  <div id="tab-stomp" class="sec active">
    <div class="hero-row">
      <button class="bigbtn freeze" id="btnFreeze" onclick="cmd({action:'toggle',id:'freeze'})">&#10022; FREEZE / PAD</button>
      <button class="bigbtn tap" id="btnTap" onclick="cmd({action:'tap'})">TAP<br/><span id="bpmTxt">74 BPM</span></button>
    </div>
    <div class="pad-grid">
      <button class="pad" id="pad-comp"   style="--c:#0ea5e9" onclick="cmd({action:'toggle',id:'comp'})"><span class="led"></span>COMP</button>
      <button class="pad" id="pad-pog"    style="--c:var(--pog)" onclick="cmd({action:'toggle',id:'pog'})"><span class="led"></span>POG</button>
      <button class="pad" id="pad-whammy" style="--c:var(--red)" onclick="cmd({action:'toggle',id:'whammy'})"><span class="led"></span>WHAMMY</button>
      <button class="pad" id="pad-wah"    style="--c:#84cc16"    onclick="cmd({action:'toggle',id:'wah'})"><span class="led"></span>WAH</button>
      <button class="pad" id="pad-ts8"    style="--c:var(--ts8)" onclick="cmd({action:'toggle',id:'ts8'})"><span class="led"></span>TS8</button>
      <button class="pad" id="pad-bb"     style="--c:var(--bb)"  onclick="cmd({action:'toggle',id:'bb'})"><span class="led"></span>BB PRE</button>
      <button class="pad" id="pad-swap"   style="--c:var(--gold)" onclick="cmd({action:'toggle',id:'swap'})"><span class="led"></span><span id="swapTxt">TS8&gt;BB</span></button>
      <button class="pad" id="pad-mod"    style="--c:#ec4899" onclick="cmd({action:'toggle',id:'mod'})"><span class="led"></span>MOD</button>
      <button class="pad" id="pad-delay"  style="--c:var(--del)" onclick="cmd({action:'toggle',id:'delay'})"><span class="led"></span>DELAY</button>
      <button class="pad" id="pad-reverb" style="--c:var(--rev)" onclick="cmd({action:'toggle',id:'reverb'})"><span class="led"></span>REVERB</button>
      <button class="pad" id="pad-cab"    style="--c:var(--cab)" onclick="cmd({action:'toggle',id:'cab'})"><span class="led"></span>CAB IR</button>
      <button class="pad" id="pad-tuner"  style="--c:var(--cyan)" onclick="cmd({action:'toggle',id:'tuner'})"><span class="led"></span>TUNER</button>
      <button class="pad" id="pad-drone"  style="--c:#fbbf24" onclick="cmd({action:'toggle',id:'pad'})"><span class="led"></span><span id="droneMini">PAD OFF</span></button>
    </div>
    <div class="px" style="padding:8px 10px;font-size:11px;color:var(--mut);display:flex;justify-content:space-between;">
      <span>ACTIVE: <span id="activePresetMini" style="color:var(--gold)">--</span></span>
      <span id="cpuMini">CPU --%</span>
    </div>
  </div>

  <div id="tab-studio" class="sec">
    <div class="px fcard">
      <div class="flbl"><span style="color:var(--cyan)">PRE / POST LOOPER</span><span id="loopStTxt" style="color:var(--gold)">EMPTY</span></div>
      <div class="hero-row" style="margin-bottom:8px;">
        <button class="bigbtn" id="mLoopRec" onclick="cmd({action:'looper',id:'rec'})">REC / PLAY</button>
        <button class="bigbtn" id="mLoopMode" onclick="cmd({action:'looper',id:'mode'})">PRE DI</button>
      </div>
      <div class="pad-grid" style="margin-bottom:0;">
        <button class="ubtn" onclick="cmd({action:'looper',id:'stop'})">STOP</button>
        <button class="ubtn" onclick="cmd({action:'looper',id:'undo'})">UNDO</button>
        <button class="ubtn" onclick="cmd({action:'looper',id:'clear'})">CLEAR</button>
      </div>
    </div>
    <div class="px fcard">
      <div class="flbl"><span style="color:var(--bb)">BACKING TRACK</span><span id="trkNameTxt" style="color:var(--sec)">No Track</span></div>
      <div class="hero-row" style="margin-bottom:8px;">
        <button class="bigbtn" id="mTrkPlay" onclick="cmd({action:'track',id:'play'})">PLAY</button>
        <button class="bigbtn" onclick="cmd({action:'track',id:'rewind'})">REWIND</button>
      </div>
      <div class="pad-grid" style="margin-bottom:10px;">
        <button class="ubtn" onclick="cmd({action:'track',id:'setA'})">SET A</button>
        <button class="ubtn" onclick="cmd({action:'track',id:'setB'})">SET B</button>
        <button class="ubtn" id="mTrkAB" onclick="cmd({action:'track',id:'loopAB'})">A-B OFF</button>
      </div>
      <div class="frow">
        <div class="flbl"><span>SPEED</span><span id="v-trackSpeed">100%</span></div>
        <input type="range" id="s-trackSpeed" min="50" max="125" step="1" value="100" oninput="slide('trackSpeed',this.value)"/>
      </div>
      <div class="frow">
        <div class="flbl"><span>TRACK VOL</span><span id="v-trackVol">-6.0 dB</span></div>
        <input type="range" id="s-trackVol" min="-36" max="0" step="0.5" value="-6" oninput="slide('trackVol',this.value)"/>
      </div>
    </div>
    <div class="px fcard">
      <div class="flbl"><span style="color:var(--del)">METRONOME</span><span id="mMetroBeat">BEAT 1</span></div>
      <div class="hero-row" style="margin-bottom:10px;">
        <button class="bigbtn" id="mMetroOn" onclick="cmd({action:'toggle',id:'metro'})">CLICK OFF</button>
        <button class="bigbtn" id="mMetroSig" onclick="cmd({action:'metroSig'})">4/4</button>
      </div>
      <div class="frow">
        <div class="flbl"><span style="color:#84cc16">GROOVE SWING</span><span id="v-metroSwing">50%</span></div>
        <input type="range" id="s-metroSwing" min="50" max="67" step="1" value="50" oninput="slide('metroSwing',this.value)"/>
      </div>
      <div class="frow">
        <div class="flbl"><span>CLICK VOL</span><span id="v-metroVol">-8.0 dB</span></div>
        <input type="range" id="s-metroVol" min="-36" max="0" step="0.5" value="-8" oninput="slide('metroVol',this.value)"/>
      </div>
    </div>
  </div>)HTML" + R"HTML(

  <div id="tab-pads" class="sec">
    <button class="bigbtn pad-off-btn" id="btnPadPower" onclick="cmd({action:'toggle',id:'pad'})">WORSHIP PAD: OFF</button>
    <div class="key-grid" id="padKeyGrid"></div>
    <div class="px fcard">
      <div class="frow">
        <div class="flbl"><span style="color:#fbbf24">PAD LEVEL</span><span id="v-padLevel">-14.0 dB</span></div>
        <input type="range" id="s-padLevel" min="-36" max="0" step="0.5" value="-14" oninput="slide('padLevel',this.value)"/>
      </div>
      <div class="frow">
        <div class="flbl"><span style="color:var(--cyan)">PAD BRIGHTNESS</span><span id="v-padTone">40%</span></div>
        <input type="range" id="s-padTone" min="0" max="100" step="1" value="40" oninput="slide('padTone',this.value)"/>
      </div>
      <div class="frow">
        <div class="flbl"><span style="color:#a5b4fc">PAD SHIMMER AIR</span><span id="v-padShimmer">35%</span></div>
        <input type="range" id="s-padShimmer" min="0" max="100" step="1" value="35" oninput="slide('padShimmer',this.value)"/>
      </div>
    </div>
  </div>

  <div id="tab-presets" class="sec">
    <select class="bank-sel" id="bankSel" onchange="cmd({action:'select_bank',index:parseInt(this.value,10)})"></select>
    <div class="preset-grid" id="presetGrid"></div>
  </div>

  <div id="tab-faders" class="sec">
    <div class="px fcard">
      <div class="frow">
        <div class="flbl"><span style="color:var(--ts8)">MASTER VOLUME</span><span id="v-master">0.0 dB</span></div>
        <input type="range" id="s-master" min="-60" max="12" step="0.5" value="0" oninput="slide('master',this.value)"/>
      </div>
      <div class="frow">
        <div class="flbl"><span style="color:var(--del)">DELAY MIX</span><span id="v-delayMix">30%</span></div>
        <input type="range" id="s-delayMix" min="0" max="100" step="1" value="30" oninput="slide('delayMix',this.value)"/>
      </div>
      <div class="frow">
        <div class="flbl"><span style="color:var(--rev)">REVERB MIX</span><span id="v-reverbMix">34%</span></div>
        <input type="range" id="s-reverbMix" min="0" max="100" step="1" value="34" oninput="slide('reverbMix',this.value)"/>
      </div>
      <div class="frow">
        <div class="flbl"><span style="color:#a5b4fc">REVERB SHIMMER</span><span id="v-shimmer">35%</span></div>
        <input type="range" id="s-shimmer" min="0" max="100" step="1" value="35" oninput="slide('shimmer',this.value)"/>
      </div>
      <div class="frow">
        <div class="flbl"><span style="color:var(--red)">WHAMMY TREADLE</span><span id="v-treadle">0%</span></div>
        <input type="range" id="s-treadle" min="0" max="100" step="1" value="0" oninput="slide('treadle',this.value)"/>
      </div>
      <div class="frow">
        <div class="flbl"><span style="color:#84cc16">WAH POSITION</span><span id="v-wahPos">50%</span></div>
        <input type="range" id="s-wahPos" min="0" max="100" step="1" value="50" oninput="slide('wahPos',this.value)"/>
      </div>
    </div>
  </div>
</div>

<script>)HTML" + R"HTML(
let dragging = null, lastSend = 0, lastPresetSig = '', lastBankSig = '', lastSceneSig = '';
function showTab(name, el) {
  document.querySelectorAll('.sec').forEach(s => s.classList.remove('active'));
  document.querySelectorAll('.tab').forEach(t => t.classList.remove('active'));
  document.getElementById('tab-' + name).classList.add('active');
  el.classList.add('active');
}
async function cmd(payload) {
  try {
    await fetch('/api/cmd', { method: 'POST', headers: {'Content-Type':'application/json'}, body: JSON.stringify(payload) });
    setTimeout(poll, 45);
  } catch (e) {}
}
const PAD_KEYS = ['C','C#','D','Eb','E','F','F#','G','Ab','A','Bb','B'];
(function initPadKeys() {
  const g = document.getElementById('padKeyGrid');
  PAD_KEYS.forEach((k, idx) => {
    const b = document.createElement('button');
    b.className = 'kbtn';
    b.id = 'pkey-' + idx;
    b.textContent = k;
    b.onclick = () => cmd({ action: 'padKey', index: idx });
    g.appendChild(b);
  });
})();
function slide(id, raw) {
  dragging = id;
  const v = parseFloat(raw);
  const isDb = (id === 'master' || id === 'padLevel' || id === 'trackVol' || id === 'metroVol');
  const isRaw = isDb || (id === 'metroSwing');
  document.getElementById('v-' + id).textContent = isDb ? (v.toFixed(1) + ' dB') : (Math.round(v) + '%');
  const now = Date.now();
  if (now - lastSend > 40) {
    lastSend = now;
    const norm = isRaw ? v : (v / 100.0);
    cmd({ action: 'param', id, value: norm });
  }
}
document.querySelectorAll('input[type=range]').forEach(el => {
  el.addEventListener('change', () => {
    const id = el.id.replace('s-', '');
    const v = parseFloat(el.value);
    const isDb = (id === 'master' || id === 'padLevel' || id === 'trackVol' || id === 'metroVol');
    const isRaw = isDb || (id === 'metroSwing');
    cmd({ action: 'param', id, value: isRaw ? v : (v / 100.0) });
    dragging = null;
  });
  el.addEventListener('pointerup', () => { dragging = null; });
  el.addEventListener('touchend', () => { dragging = null; });
});
function setOn(id, on) {
  const el = document.getElementById(id);
  if (el) el.classList.toggle('on', !!on);
}
async function poll() {
  try {
    const r = await fetch('/api/state', { cache: 'no-store' });
    const s = await r.json();
    document.getElementById('sysPill').textContent = s.bpm + ' BPM';
    document.getElementById('bpmTxt').textContent = s.bpm + ' BPM';
    document.getElementById('cpuMini').textContent = 'CPU ' + s.cpu + '% | ' + s.latMs + 'ms';

    const sb = Number(s.soloBoostDb || 0);
    const sp = document.getElementById('soloPill');
    if (sb > 0.05) { sp.textContent = 'SOLO +' + sb.toFixed(1) + 'dB'; sp.classList.add('on'); }
    else { sp.classList.remove('on'); }

    const ctrls = s.ctrlMacros || [];
    const cg = document.getElementById('ctrlGrid');
    if (cg.children.length !== ctrls.length) {
      cg.innerHTML = '';
      ctrls.forEach((c, idx) => {
        const b = document.createElement('button');
        b.className = 'cbtn';
        b.id = 'ctrl-btn-' + idx;
        b.onclick = () => cmd({ cmd: 'trigger_ctrl', index: idx });
        cg.appendChild(b);
      });
    }
    ctrls.forEach((c, idx) => {
      const b = document.getElementById('ctrl-btn-' + idx);
      if (!b) return;
      b.style.setProperty('--cc', c.color || '#f59e0b');
      b.classList.toggle('on', !!c.active);
      const cntTxt = (c.assignCount > 0) ? (c.assignCount + 'x') : '--';
      b.innerHTML = '<span>' + (c.active ? '&#9733; ' : '') + (c.label || ('CTRL ' + (idx + 1))) + '</span><span class="cnt">' + cntTxt + '</span>';
    });

    setOn('btnFreeze', s.freeze);
    setOn('pad-comp', s.comp); setOn('pad-mod', s.mod);
    setOn('pad-pog', s.pog); setOn('pad-whammy', s.whammy); setOn('pad-wah', s.wah);
    setOn('pad-ts8', s.ts8); setOn('pad-bb', s.bb);
    setOn('pad-swap', s.swap); setOn('pad-delay', s.delay);
    setOn('pad-reverb', s.reverb); setOn('pad-cab', s.cab);
    setOn('pad-tuner', s.tuner); setOn('pad-drone', s.padEnabled);
    document.getElementById('swapTxt').textContent = s.swap ? 'BB>TS8' : 'TS8>BB';
    document.getElementById('droneMini').textContent = s.padEnabled ? ('PAD ' + (s.padKeyName || 'G')) : 'PAD OFF';

    const capoBtn = document.getElementById('capoBtn');
    capoBtn.textContent = (s.transpose === 0) ? 'CAPO 0' : ('CAPO ' + (s.transpose > 0 ? '+' : '') + s.transpose);
    capoBtn.style.color = (s.transpose === 0) ? '#f4f7ff' : '#facc15';

    const outBtn = document.getElementById('outProfBtn');
    const isPa = (s.globalEqProfile === 1);
    outBtn.textContent = isPa ? 'OUT: PA / FOH' : 'OUT: PHONES';
    outBtn.className = 'ubtn ' + (isPa ? 'pa' : 'ph');

    const padPwr = document.getElementById('btnPadPower');
    padPwr.classList.toggle('on', !!s.padEnabled);
    padPwr.textContent = s.padEnabled ? ('PAD ON: KEY OF ' + (s.padKeyName || 'G') + ' (TAP TO FADE OUT)') : 'WORSHIP PAD: OFF (TAP KEY)';
    for (let k = 0; k < 12; ++k) setOn('pkey-' + k, !!s.padEnabled && s.padKey === k);

    if (dragging !== 'padLevel' && s.padLevelDb !== undefined) {
      document.getElementById('s-padLevel').value = s.padLevelDb;
      document.getElementById('v-padLevel').textContent = Number(s.padLevelDb).toFixed(1) + ' dB';
    }
    if (dragging !== 'padTone' && s.padTone !== undefined) {
      const pt = Math.round(s.padTone * 100);
      document.getElementById('s-padTone').value = pt;
      document.getElementById('v-padTone').textContent = pt + '%';
    }
    if (dragging !== 'padShimmer' && s.padShimmer !== undefined) {
      const ps = Math.round(s.padShimmer * 100);
      document.getElementById('s-padShimmer').value = ps;
      document.getElementById('v-padShimmer').textContent = ps + '%';
    }

    const scList = s.scenes || [];
    const activeSc = s.activeScene || 0;
    const scSig = activeSc + '|' + scList.map(x => (x.name || '') + ':' + (x.color || '')).join('|');
    if (scSig !== lastSceneSig && scList.length === 8) {
      lastSceneSig = scSig;
      const sg = document.getElementById('sceneGrid');
      sg.innerHTML = '';
      scList.forEach((sc, idx) => {
        const b = document.createElement('button');
        b.className = 'sbtn' + (idx === activeSc ? ' on' : '');
        b.style.setProperty('--sc', sc.color || '#38BDF8');
        b.textContent = (idx + 1) + ':' + (sc.name || ('S' + (idx + 1)));
        b.onclick = () => cmd({ action: 'select_scene', index: idx });
        sg.appendChild(b);
      });
    }

    const banks = s.banks || [];
    const activeBank = s.activeBank || 0;
    const bSig = activeBank + '|' + banks.join('||');
    if (bSig !== lastBankSig && banks.length > 0) {
      lastBankSig = bSig;
      const bs = document.getElementById('bankSel');
      bs.innerHTML = '';
      banks.forEach((bn, idx) => {
        const o = document.createElement('option');
        o.value = String(idx);
        o.textContent = 'BANK: ' + bn;
        if (idx === activeBank) o.selected = true;
        bs.appendChild(o);
      });
    }

    const names = s.presets || [];
    const active = s.activePreset || 0;
    const activeScName = (scList[activeSc] && scList[activeSc].name) ? (' [' + scList[activeSc].name + ']') : '';
    document.getElementById('activePresetMini').textContent = (names[active] || '--') + activeScName;

    const sig = activeBank + '|' + active + '|' + names.join('||');
    if (sig !== lastPresetSig) {
      lastPresetSig = sig;
      const grid = document.getElementById('presetGrid');
      grid.innerHTML = '';
      names.forEach((n, idx) => {
        const b = document.createElement('button');
        b.className = 'pbtn' + (idx === active ? ' on' : '');
        const pc = String(idx).padStart(2, '0');
        b.innerHTML = '<span>' + (idx === active ? '&#9654; ' : '') + n + '</span><span class="pc">PC ' + pc + '</span>';
        b.onclick = () => cmd({ action: 'select_patch', index: idx });
        grid.appendChild(b);
      });
    }

    if (dragging !== 'master') {
      document.getElementById('s-master').value = s.masterDb;
      document.getElementById('v-master').textContent = Number(s.masterDb).toFixed(1) + ' dB';
    }
    if (dragging !== 'delayMix') {
      const dm = Math.round(s.delayMix * 100);
      document.getElementById('s-delayMix').value = dm;
      document.getElementById('v-delayMix').textContent = dm + '%';
    }
    if (dragging !== 'reverbMix') {
      const rm = Math.round(s.reverbMix * 100);
      document.getElementById('s-reverbMix').value = rm;
      document.getElementById('v-reverbMix').textContent = rm + '%';
    }
    if (dragging !== 'shimmer') {
      const sh = Math.round(s.shimmer * 100);
      document.getElementById('s-shimmer').value = sh;
      document.getElementById('v-shimmer').textContent = sh + '%';
    }
    if (dragging !== 'treadle') {
      const tr = Math.round(s.treadle * 100);
      document.getElementById('s-treadle').value = tr;
      document.getElementById('v-treadle').textContent = tr + '%';
    }
    if (dragging !== 'wahPos' && s.wahPos !== undefined) {
      const wp = Math.round(s.wahPos * 100);
      document.getElementById('s-wahPos').value = wp;
      document.getElementById('v-wahPos').textContent = wp + '%';
    }

    const lsNames = ['EMPTY', 'WAIT...', 'REC', 'PLAY', 'OVERDUB', 'STOP'];
    const ls = s.looperState || 0;
    document.getElementById('loopStTxt').textContent = lsNames[ls] + ' ' + (s.looperLenSec || 0) + 's';
    const lRec = document.getElementById('mLoopRec');
    lRec.textContent = (ls === 2) ? 'REC -> PLAY' : (ls === 3 ? 'PLAY -> DUB' : (ls === 4 ? 'DUB -> PLAY' : 'REC / PLAY'));
    lRec.style.background = (ls === 2) ? '#DC2626' : (ls === 3 ? '#15803D' : (ls === 4 ? '#D97706' : '#22294A'));
    document.getElementById('mLoopMode').textContent = s.looperPost ? 'POST JAM' : 'PRE DI';

    document.getElementById('trkNameTxt').textContent = s.activeTrack || 'No Track';
    const tp = document.getElementById('mTrkPlay');
    tp.textContent = s.trackPlaying ? 'PAUSE' : 'PLAY';
    tp.style.background = s.trackPlaying ? '#15803D' : '#1D4ED8';
    const tab = document.getElementById('mTrkAB');
    tab.textContent = s.trackLoopAB ? 'A-B ON' : 'A-B OFF';
    tab.style.color = s.trackLoopAB ? '#FACC15' : '#EAF0F6';
    if (dragging !== 'trackSpeed' && s.trackSpeed !== undefined) {
      document.getElementById('s-trackSpeed').value = s.trackSpeed;
      document.getElementById('v-trackSpeed').textContent = s.trackSpeed + '%';
    }
    if (dragging !== 'trackVol' && s.trackVolDb !== undefined) {
      document.getElementById('s-trackVol').value = s.trackVolDb;
      document.getElementById('v-trackVol').textContent = Number(s.trackVolDb).toFixed(1) + ' dB';
    }
    const sigNames = ['4/4', '3/4', '6/8', '2/4'];
    const mo = document.getElementById('mMetroOn');
    mo.textContent = s.metroOn ? 'CLICK ON' : 'CLICK OFF';
    mo.style.background = s.metroOn ? '#0F766E' : '#22294A';
    document.getElementById('mMetroSig').textContent = sigNames[s.metroTimeSig || 0];
    document.getElementById('mMetroBeat').textContent = 'BEAT ' + ((s.metroBeat || 0) + 1);
    if (dragging !== 'metroSwing' && s.metroSwing !== undefined) {
      document.getElementById('s-metroSwing').value = s.metroSwing;
      document.getElementById('v-metroSwing').textContent = s.metroSwing + '%';
    }
    if (dragging !== 'metroVol' && s.metroVolDb !== undefined) {
      document.getElementById('s-metroVol').value = s.metroVolDb;
      document.getElementById('v-metroVol').textContent = Number(s.metroVolDb).toFixed(1) + ' dB';
    }
  } catch (e) {
    document.getElementById('sysPill').textContent = 'OFFLINE';
  }
}
poll();
setInterval(poll, 320);
</script>
</body>
</html>)HTML";
    return kHtml;
}

} // namespace worship
