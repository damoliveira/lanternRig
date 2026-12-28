#include "Audio/SignalChainGraph.h"
#include <algorithm>

namespace worship
{

// =============================================================================
// Node Metadata & Lookup
// =============================================================================
const char* ChainTopology::getNodeKey(ChainNodeType node) noexcept
{
    static constexpr const char* keys[] = {"instance1","instance2","instance3","instance4","instance5","instance6","instance7","instance8","instance9","instance10","instance11","instance12","instance13","instance14","instance15","instance16"};
    if (isExtra(node)) return keys[extraIndex(node)];
    switch (node)
    {
        case ChainNodeType::Gate:      return "gate";
        case ChainNodeType::Comp:      return "comp";
        case ChainNodeType::Pog:       return "pog";
        case ChainNodeType::Whammy:    return "whammy";
        case ChainNodeType::Wah:       return "wah";
        case ChainNodeType::Ts8:       return "ts8";
        case ChainNodeType::Bb:        return "bb";
        case ChainNodeType::AmpA:      return "ampA";
        case ChainNodeType::AmpB:      return "ampB";
        case ChainNodeType::CabA:      return "cabA";
        case ChainNodeType::CabB:      return "cabB";
        case ChainNodeType::SoloBoost: return "solo";
        case ChainNodeType::Mod:       return "mod";
        case ChainNodeType::Delay:     return "delay";
        case ChainNodeType::Reverb:    return "reverb";
        case ChainNodeType::Mod2:      return "mod2";
        case ChainNodeType::Delay2:    return "delay2";
        case ChainNodeType::Reverb2:   return "reverb2";
        case ChainNodeType::Swell:     return "autoSwell";
        case ChainNodeType::Eq:        return "chainEq";
        default:                       return "none";
    }
}

const char* ChainTopology::getNodeShortLabel(ChainNodeType node) noexcept
{
    switch (node)
    {
        case ChainNodeType::Gate:      return "GATE";
        case ChainNodeType::Comp:      return "COMP";
        case ChainNodeType::Pog:       return "FX";
        case ChainNodeType::Whammy:    return "WHAMMY";
        case ChainNodeType::Wah:       return "WAH";
        case ChainNodeType::Ts8:       return "OD: TS8";
        case ChainNodeType::Bb:        return "OD: BB";
        case ChainNodeType::AmpA:      return "AMP";
        case ChainNodeType::AmpB:      return "AMP 2";
        case ChainNodeType::CabA:      return "CAB A";
        case ChainNodeType::CabB:      return "CAB B";
        case ChainNodeType::SoloBoost: return "BOOST";
        case ChainNodeType::Mod:       return "MOD";
        case ChainNodeType::Delay:     return "DELAY";
        case ChainNodeType::Reverb:    return "REVERB";
        case ChainNodeType::Mod2:      return "MOD 2";
        case ChainNodeType::Delay2:    return "DELAY 2";
        case ChainNodeType::Reverb2:   return "REVERB 2";
        case ChainNodeType::Swell:     return "SWELL";
        case ChainNodeType::Eq:        return "EQ";
        default:                       return "---";
    }
}

const char* ChainTopology::getNodeFullName(ChainNodeType node) noexcept
{
    switch (node)
    {
        case ChainNodeType::Gate:      return "Smart Noise Gate";
        case ChainNodeType::Comp:      return "Parallel Compressor";
        case ChainNodeType::Pog:       return "FX";
        case ChainNodeType::Whammy:    return "Whammy Pitch Bend";
        case ChainNodeType::Wah:       return "Wah / Auto-Wah";
        case ChainNodeType::Ts8:       return "OD 2 (TS8 / BB)";
        case ChainNodeType::Bb:        return "OD 1 (BB / TS8)";
        case ChainNodeType::AmpA:      return "Amp 1 (NAM / 4x DSP)";
        case ChainNodeType::AmpB:      return "Amp B";
        case ChainNodeType::CabA:      return "Cab A (IR)";
        case ChainNodeType::CabB:      return "Cab B (IR)";
        case ChainNodeType::SoloBoost: return "Clean Solo Boost";
        case ChainNodeType::Mod:       return "Modulation 1 (Chorus/Phaser/Trem)";
        case ChainNodeType::Delay:     return "Stereo Delay 1";
        case ChainNodeType::Reverb:    return "Stereo Reverb 1";
        case ChainNodeType::Mod2:      return "Modulation 2 (Phaser/Chorus/Trem)";
        case ChainNodeType::Delay2:    return "Stereo Delay 2";
        case ChainNodeType::Reverb2:   return "Stereo Reverb 2";
        case ChainNodeType::Swell:     return "Auto Swell";
        case ChainNodeType::Eq:        return "Studio EQ";
        default:                       return "None";
    }
}

ChainNodeType ChainTopology::nodeFromKey(const juce::String& key) noexcept
{
    if (key.equalsIgnoreCase("od1")) return ChainNodeType::Bb;
    if (key.equalsIgnoreCase("od2")) return ChainNodeType::Ts8;
    for (int i = 1; i < static_cast<int>(ChainNodeType::Count); ++i)
    {
        const auto n = static_cast<ChainNodeType>(i);
        if (key.equalsIgnoreCase(getNodeKey(n)))
            return n;
    }
    return ChainNodeType::None;
}

bool ChainTopology::isStereoCapable(ChainNodeType node) noexcept
{
    return node == ChainNodeType::CabA
        || node == ChainNodeType::Swell
        || node == ChainNodeType::SoloBoost
        || node == ChainNodeType::Mod
        || node == ChainNodeType::Mod2
        || node == ChainNodeType::Delay
        || node == ChainNodeType::Delay2
        || node == ChainNodeType::Reverb
        || node == ChainNodeType::Reverb2 || node == ChainNodeType::Eq;
}

bool ChainTopology::isRemovable(ChainNodeType node) noexcept
{
    return node != ChainNodeType::None && node != ChainNodeType::Count;
}

// =============================================================================
// ChainStage & ChainTopology Queries
// =============================================================================
bool ChainStage::contains(ChainNodeType node) const noexcept
{
    for (int i = 0; i < topCount; ++i)
        if (topNodes[static_cast<size_t>(i)] == node) return true;
    if (isParallel)
    {
        for (int i = 0; i < bottomCount; ++i)
            if (bottomNodes[static_cast<size_t>(i)] == node) return true;
    }
    return false;
}

bool ChainTopology::findNode(ChainNodeType node, int& outStageIdx, bool& outIsBottom, int& outLaneIdx) const noexcept
{
    if (node == ChainNodeType::None || node >= ChainNodeType::Count)
        return false;

    for (int s = 0; s < stageCount; ++s)
    {
        const auto& st = stages[static_cast<size_t>(s)];
        for (int i = 0; i < st.topCount; ++i)
        {
            if (st.topNodes[static_cast<size_t>(i)] == node)
            {
                outStageIdx = s;
                outIsBottom = false;
                outLaneIdx  = i;
                return true;
            }
        }
        if (st.isParallel)
        {
            for (int i = 0; i < st.bottomCount; ++i)
            {
                if (st.bottomNodes[static_cast<size_t>(i)] == node)
                {
                    outStageIdx = s;
                    outIsBottom = true;
                    outLaneIdx  = i;
                    return true;
                }
            }
        }
    }
    return false;
}

bool ChainTopology::contains(ChainNodeType node) const noexcept
{
    int s = -1, l = -1;
    bool b = false;
    return findNode(node, s, b, l);
}

ChainNodeType ChainTopology::available(ChainNodeType requested) const noexcept
{
    using N = ChainNodeType;
    if (totalNodeCount() >= kMaxStages || requested == N::None) return N::None;
    if (requested >= N::Extra && requested != N::Swell) return N::None;
    if (requested != N::Swell && !contains(requested)) return requested;
    for (auto pair : {std::pair{N::Delay,N::Delay2}, {N::Reverb,N::Reverb2}, {N::Mod,N::Mod2},
                      {N::AmpA,N::AmpB}, {N::CabA,N::CabB}, {N::Bb,N::Ts8}})
        if (requested == pair.first && !contains(pair.second)) return pair.second;
    for (int i=int(N::Extra); i<int(N::Count); ++i)
        if (!contains(N(i))) return N(i);
    return N::None;
}

juce::String ChainTopology::label(ChainNodeType n) const
{
    if (!isExtra(n)) return getNodeShortLabel(n);
    using N = ChainNodeType;
    const auto type=kind(n);
    int ordinal=(type==N::Delay || type==N::Reverb || type==N::Mod || type==N::CabA
                 || type==N::AmpA || type==N::Bb) ? 3 : 2;
    if (type == N::Swell) ordinal = 1;
    for (int i=0;i<extraIndex(n);++i)
        if (kinds[i]==type && contains(N(int(N::Extra)+i))) ++ordinal;
    juce::String name = getNodeShortLabel(type);
    if (type==N::CabA) name="CAB";
    if (type==N::Bb) name="OD";
    return name+" "+juce::String(ordinal);
}

int ChainTopology::totalNodeCount() const noexcept
{
    int total = 0;
    for (int s = 0; s < stageCount; ++s)
    {
        total += stages[static_cast<size_t>(s)].topCount;
        if (stages[static_cast<size_t>(s)].isParallel)
            total += stages[static_cast<size_t>(s)].bottomCount;
    }
    return total;
}

bool ChainTopology::hasAnyParallelSplit() const noexcept
{
    for (int s = 0; s < stageCount; ++s)
        if (stages[static_cast<size_t>(s)].isParallel)
            return true;
    return false;
}

// =============================================================================
// Safe UI-Thread Graph Mutations
// =============================================================================
bool ChainTopology::insertSeriesAt(ChainNodeType node, int stageIdx) noexcept
{
    if (node == ChainNodeType::None || node >= ChainNodeType::Count)
        return false;
    if (contains(node) || totalNodeCount() >= kMaxStages)
        return false;

    const int clamped = std::clamp(stageIdx, 0, stageCount);
    for (int i = stageCount; i > clamped; --i)
        stages[static_cast<size_t>(i)] = stages[static_cast<size_t>(i - 1)];

    ChainStage st;
    st.isParallel  = false;
    st.topNodes[0] = node;
    st.topCount    = 1;
    stages[static_cast<size_t>(clamped)] = st;
    ++stageCount;
    return true;
}

bool ChainTopology::insertIntoParallelLane(ChainNodeType node, int stageIdx, bool bottomLane, int laneIdx) noexcept
{
    if (node == ChainNodeType::None || node >= ChainNodeType::Count)
        return false;
    if (totalNodeCount() >= kMaxStages || contains(node) || stageIdx < 0 || stageIdx >= stageCount)
        return false;

    auto& st = stages[static_cast<size_t>(stageIdx)];
    if (!st.isParallel)
        return splitStageWithParallel(stageIdx, node, bottomLane);

    auto& arr = bottomLane ? st.bottomNodes : st.topNodes;
    int&  cnt = bottomLane ? st.bottomCount : st.topCount;
    if (cnt >= ChainStage::kMaxPerLane)
        return false;

    const int clamped = std::clamp(laneIdx, 0, cnt);
    for (int i = cnt; i > clamped; --i)
        arr[static_cast<size_t>(i)] = arr[static_cast<size_t>(i - 1)];
    arr[static_cast<size_t>(clamped)] = node;
    ++cnt;
    return true;
}

bool ChainTopology::splitStageWithParallel(int stageIdx, ChainNodeType parallelNode, bool placeNewOnBottom) noexcept
{
    if (parallelNode == ChainNodeType::None || parallelNode >= ChainNodeType::Count)
        return false;
    if (totalNodeCount() >= kMaxStages || contains(parallelNode) || stageIdx < 0 || stageIdx >= stageCount)
        return false;

    auto& st = stages[static_cast<size_t>(stageIdx)];
    if (st.isParallel)
        return insertIntoParallelLane(parallelNode, stageIdx, placeNewOnBottom,
                                      placeNewOnBottom ? st.bottomCount : st.topCount);

    st.isParallel = true;
    if (placeNewOnBottom)
    {
        st.bottomNodes[0] = parallelNode;
        st.bottomCount    = 1;
    }
    else
    {
        st.bottomNodes    = st.topNodes;
        st.bottomCount    = st.topCount;
        st.topNodes.fill(ChainNodeType::None);
        st.topNodes[0]    = parallelNode;
        st.topCount       = 1;
    }
    st.merge = ParallelMergeConfig{};
    return true;
}

bool ChainTopology::removeNode(ChainNodeType node) noexcept
{
    int stageIdx = -1, laneIdx = -1;
    bool isBottom = false;
    if (!findNode(node, stageIdx, isBottom, laneIdx))
        return false;

    auto& st = stages[static_cast<size_t>(stageIdx)];
    auto& arr = isBottom ? st.bottomNodes : st.topNodes;
    int&  cnt = isBottom ? st.bottomCount : st.topCount;

    for (int i = laneIdx; i + 1 < cnt; ++i)
        arr[static_cast<size_t>(i)] = arr[static_cast<size_t>(i + 1)];
    arr[static_cast<size_t>(cnt - 1)] = ChainNodeType::None;
    --cnt;

    if (!st.isParallel)
    {
        if (st.topCount == 0)
        {
            for (int i = stageIdx; i + 1 < stageCount; ++i)
                stages[static_cast<size_t>(i)] = stages[static_cast<size_t>(i + 1)];
            stages[static_cast<size_t>(stageCount - 1)] = ChainStage{};
            --stageCount;
        }
        return true;
    }

    // Parallel stage auto-collapse when one lane becomes empty!
    if (st.topCount == 0 && st.bottomCount == 0)
    {
        for (int i = stageIdx; i + 1 < stageCount; ++i)
            stages[static_cast<size_t>(i)] = stages[static_cast<size_t>(i + 1)];
        stages[static_cast<size_t>(stageCount - 1)] = ChainStage{};
        --stageCount;
    }
    else if (st.topCount == 0 || st.bottomCount == 0)
    {
        // Promote remaining lane back into individual series stages cleanly
        const auto remNodes = (st.topCount > 0) ? st.topNodes : st.bottomNodes;
        const int  remCount = (st.topCount > 0) ? st.topCount : st.bottomCount;

        // Replace current stage with remNodes[0] as series, then insert any remaining remNodes[1..]
        st = ChainStage{};
        st.isParallel  = false;
        st.topNodes[0] = remNodes[0];
        st.topCount    = 1;

        for (int r = 1; r < remCount && stageCount < kMaxStages; ++r)
            insertSeriesAt(remNodes[static_cast<size_t>(r)], stageIdx + r);
    }

    return true;
}

bool ChainTopology::moveNodeToSeries(ChainNodeType node, int targetStageIdx) noexcept
{
    int srcStage = -1, srcLane = -1;
    bool srcBottom = false;
    if (!findNode(node, srcStage, srcBottom, srcLane))
        return false;

    const bool wasStandaloneSeries = !stages[static_cast<size_t>(srcStage)].isParallel;
    int adjTarget = targetStageIdx;
    if (wasStandaloneSeries && srcStage < targetStageIdx)
        --adjTarget;

    removeNode(node);
    return insertSeriesAt(node, std::clamp(adjTarget, 0, stageCount));
}

bool ChainTopology::moveNodeToParallelWith(ChainNodeType dragged, ChainNodeType targetNode, bool dropOnBottom) noexcept
{
    if (dragged == targetNode || !contains(dragged) || !contains(targetNode))
        return false;

    removeNode(dragged);

    int tgtStage = -1, tgtLane = -1;
    bool tgtBottom = false;
    if (!findNode(targetNode, tgtStage, tgtBottom, tgtLane))
        return insertSeriesAt(dragged, stageCount);

    auto& st = stages[static_cast<size_t>(tgtStage)];
    if (!st.isParallel)
        return splitStageWithParallel(tgtStage, dragged, dropOnBottom);

    // If already parallel, drop into the opposite or chosen lane cleanly
    return insertIntoParallelLane(dragged, tgtStage, dropOnBottom,
                                  dropOnBottom ? st.bottomCount : st.topCount);
}

void ChainTopology::syncDriveOrder(bool bbFirst) noexcept
{
    int tsS = -1, tsL = -1, bbS = -1, bbL = -1;
    bool tsB = false, bbB = false;
    if (!findNode(ChainNodeType::Ts8, tsS, tsB, tsL) || !findNode(ChainNodeType::Bb, bbS, bbB, bbL))
        return;

    if (tsS == bbS && tsB == bbB)
    {
        const bool curBbFirst = (bbL < tsL);
        if (curBbFirst != bbFirst)
        {
            auto& arr = tsB ? stages[static_cast<size_t>(tsS)].bottomNodes
                            : stages[static_cast<size_t>(tsS)].topNodes;
            std::swap(arr[static_cast<size_t>(tsL)], arr[static_cast<size_t>(bbL)]);
        }
    }
    else if (!stages[static_cast<size_t>(tsS)].isParallel && !stages[static_cast<size_t>(bbS)].isParallel)
    {
        const bool curBbFirst = (bbS < tsS);
        if (curBbFirst != bbFirst)
            std::swap(stages[static_cast<size_t>(tsS)].topNodes[0],
                      stages[static_cast<size_t>(bbS)].topNodes[0]);
    }
}

// =============================================================================
// Factory Templates
// =============================================================================
ChainTopology ChainTopology::makeDefaultSeries(bool bbFirst) noexcept
{
    ChainTopology t;
    const ChainNodeType seq[] = {
        ChainNodeType::Gate,
        ChainNodeType::Pog,
        ChainNodeType::Wah,
        bbFirst ? ChainNodeType::Bb  : ChainNodeType::Ts8,
        bbFirst ? ChainNodeType::Ts8 : ChainNodeType::Bb,
        ChainNodeType::AmpA,
        ChainNodeType::CabA,
        ChainNodeType::SoloBoost,
        ChainNodeType::Mod,
        ChainNodeType::Delay,
        ChainNodeType::Reverb
    };
    for (auto n : seq)
        t.insertSeriesAt(n, t.stageCount);
    return t;
}

ChainTopology ChainTopology::makeDualAmpStereo() noexcept
{
    ChainTopology t;
    const ChainNodeType pre[] = {
        ChainNodeType::Gate,
        ChainNodeType::Pog,
        ChainNodeType::Wah,
        ChainNodeType::Bb,
        ChainNodeType::Ts8
    };
    for (auto n : pre)
        t.insertSeriesAt(n, t.stageCount);

    // Parallel Dual Amp Stage: [Amp A -> Cab A] || [Amp B -> Cab B]
    const int ampStageIdx = t.stageCount;
    t.insertSeriesAt(ChainNodeType::AmpA, ampStageIdx);
    t.splitStageWithParallel(ampStageIdx, ChainNodeType::AmpB, true);
    t.insertIntoParallelLane(ChainNodeType::CabA, ampStageIdx, false, 1);
    t.insertIntoParallelLane(ChainNodeType::CabB, ampStageIdx, true,  1);
    t.stages[static_cast<size_t>(ampStageIdx)].merge.panTop    = -0.80f;
    t.stages[static_cast<size_t>(ampStageIdx)].merge.panBottom = +0.80f;

    const ChainNodeType post[4] = {
        ChainNodeType::SoloBoost,
        ChainNodeType::Mod,
        ChainNodeType::Delay,
        ChainNodeType::Reverb
    };
    for (auto n : post)
        t.insertSeriesAt(n, t.stageCount);
    return t;
}

ChainTopology ChainTopology::makeParallelAmbience() noexcept
{
    ChainTopology t;
    const ChainNodeType pre[] = {
        ChainNodeType::Gate,
        ChainNodeType::Pog,
        ChainNodeType::Wah,
        ChainNodeType::Bb,
        ChainNodeType::Ts8,
        ChainNodeType::AmpA,
        ChainNodeType::CabA,
        ChainNodeType::SoloBoost
    };
    for (auto n : pre)
        t.insertSeriesAt(n, t.stageCount);

    const int ambIdx = t.stageCount;
    t.insertSeriesAt(ChainNodeType::Delay, ambIdx);
    t.splitStageWithParallel(ambIdx, ChainNodeType::Reverb, true);
    t.stages[static_cast<size_t>(ambIdx)].merge.panTop    = 0.0f;
    t.stages[static_cast<size_t>(ambIdx)].merge.panBottom = 0.0f;
    return t;
}

ChainTopology ChainTopology::makeReferenceMultiSplit() noexcept
{
    // Exact reference image layout:
    // IN -> [GATE] -> [TS9] -> [CHORUS || PHASER] -> [AMP] -> [CAB IR] -> [DELAY 1 || REVERB] -> [DELAY 2] -> OUT
    ChainTopology t;
    t.insertSeriesAt(ChainNodeType::Gate, t.stageCount);
    t.insertSeriesAt(ChainNodeType::Ts8,  t.stageCount);

    const int modSplit = t.stageCount;
    t.insertSeriesAt(ChainNodeType::Mod, modSplit);
    t.splitStageWithParallel(modSplit, ChainNodeType::Mod2, true);
    t.stages[static_cast<size_t>(modSplit)].merge.panTop    = -0.35f;
    t.stages[static_cast<size_t>(modSplit)].merge.panBottom = +0.35f;

    t.insertSeriesAt(ChainNodeType::AmpA, t.stageCount);
    t.insertSeriesAt(ChainNodeType::CabA, t.stageCount);

    const int ambSplit = t.stageCount;
    t.insertSeriesAt(ChainNodeType::Delay, ambSplit);
    t.splitStageWithParallel(ambSplit, ChainNodeType::Reverb, true);
    t.stages[static_cast<size_t>(ambSplit)].merge.panTop    = 0.0f;
    t.stages[static_cast<size_t>(ambSplit)].merge.panBottom = 0.0f;

    t.insertSeriesAt(ChainNodeType::Delay2, t.stageCount);
    return t;
}

// =============================================================================
// JSON Serialization (with 100% backward-compatible legacy migration!)
// =============================================================================
juce::var ChainTopology::toJsonVar() const
{
    auto* root = new juce::DynamicObject();
    root->setProperty("graphVersion", totalNodeCount()>kMaxStages ? 2 : 3);
    for (int i=0; i<16; ++i)
    {
        const auto n = ChainNodeType(int(ChainNodeType::Extra)+i);
        if (contains(n)) root->setProperty(getNodeKey(n), getNodeKey(kinds[i]));
    }

    juce::Array<juce::var> stagesArr;
    for (int s = 0; s < stageCount; ++s)
    {
        const auto& st = stages[static_cast<size_t>(s)];
        auto* so = new juce::DynamicObject();
        so->setProperty("isParallel", st.isParallel);

        juce::Array<juce::var> topArr;
        for (int i = 0; i < st.topCount; ++i)
            topArr.add(juce::String(getNodeKey(st.topNodes[static_cast<size_t>(i)])));
        so->setProperty("top", topArr);

        if (st.isParallel)
        {
            juce::Array<juce::var> botArr;
            for (int i = 0; i < st.bottomCount; ++i)
                botArr.add(juce::String(getNodeKey(st.bottomNodes[static_cast<size_t>(i)])));
            so->setProperty("bottom", botArr);

            auto* mo = new juce::DynamicObject();
            mo->setProperty("balance",           st.merge.balance);
            mo->setProperty("panTop",            st.merge.panTop);
            mo->setProperty("panBottom",         st.merge.panBottom);
            mo->setProperty("levelTopDb",        st.merge.levelTopDb);
            mo->setProperty("levelBottomDb",     st.merge.levelBottomDb);
            mo->setProperty("phaseInvertBottom", st.merge.phaseInvertBottom);
            mo->setProperty("irDelayMs", st.merge.irDelayMs);
            mo->setProperty("irFlipB", st.merge.irFlipB);
            mo->setProperty("irPair", st.merge.irPair);
            so->setProperty("merge", juce::var(mo));
        }

        stagesArr.add(juce::var(so));
    }

    root->setProperty("stages", stagesArr);
    return juce::var(root);
}

bool ChainTopology::fromJsonVar(const juce::var& v, ChainTopology& out)
{
    auto* obj = v.getDynamicObject();
    if (obj == nullptr)
        return false;

    ChainTopology parsed;
    for (int i=0; i<16; ++i)
    {
        const auto n = ChainNodeType(int(ChainNodeType::Extra)+i);
        const auto key = obj->getProperty(getNodeKey(n)).toString();
        const auto type = nodeFromKey(key);
        if (key.equalsIgnoreCase(getNodeKey(ChainNodeType::Swell))) parsed.kinds[i] = ChainNodeType::Swell;
        else if (type < ChainNodeType::Extra) parsed.kinds[i] = type;
    }

    // Modern Multi-Split v2 format ("stages")
    if (obj->hasProperty("stages"))
    {
        if (auto* arr = obj->getProperty("stages").getArray())
        {
            for (const auto& sv : *arr)
            {
                if (parsed.stageCount >= kMaxStages)
                    break;
                auto* so = sv.getDynamicObject();
                if (so == nullptr)
                    continue;

                const bool isPar = static_cast<bool>(so->getProperty("isParallel"));
                ChainStage st;
                st.isParallel = isPar;

                if (auto* tArr = so->getProperty("top").getArray())
                {
                    for (const auto& item : *tArr)
                    {
                        const auto n = nodeFromKey(item.toString());
                        if (n != ChainNodeType::None && !parsed.contains(n) && !st.contains(n) && st.topCount < ChainStage::kMaxPerLane)
                            st.topNodes[static_cast<size_t>(st.topCount++)] = n;
                    }
                }

                if (isPar)
                {
                    if (auto* bArr = so->getProperty("bottom").getArray())
                    {
                        for (const auto& item : *bArr)
                        {
                            const auto n = nodeFromKey(item.toString());
                            if (n != ChainNodeType::None && !parsed.contains(n) && !st.contains(n)
                                && st.bottomCount < ChainStage::kMaxPerLane)
                            {
                                st.bottomNodes[static_cast<size_t>(st.bottomCount++)] = n;
                            }
                        }
                    }

                    if (auto* mo = so->getProperty("merge").getDynamicObject())
                    {
                        if (mo->hasProperty("balance"))           st.merge.balance           = std::clamp(static_cast<float>(mo->getProperty("balance")), 0.0f, 1.0f);
                        if (mo->hasProperty("panTop"))            st.merge.panTop            = std::clamp(static_cast<float>(mo->getProperty("panTop")), -1.0f, 1.0f);
                        if (mo->hasProperty("panBottom"))         st.merge.panBottom         = std::clamp(static_cast<float>(mo->getProperty("panBottom")), -1.0f, 1.0f);
                        if (mo->hasProperty("levelTopDb"))        st.merge.levelTopDb        = std::clamp(static_cast<float>(mo->getProperty("levelTopDb")), -24.0f, 12.0f);
                        if (mo->hasProperty("levelBottomDb"))     st.merge.levelBottomDb     = std::clamp(static_cast<float>(mo->getProperty("levelBottomDb")), -24.0f, 12.0f);
                        if (mo->hasProperty("phaseInvertBottom")) st.merge.phaseInvertBottom = static_cast<bool>(mo->getProperty("phaseInvertBottom"));
                        const float ms = float(mo->getProperty("irDelayMs"));
                        if (std::isfinite(ms) && std::abs(ms) <= 5.f)
                        {
                            st.merge.irDelayMs = ms;
                            st.merge.irFlipB = bool(mo->getProperty("irFlipB"));
                            st.merge.irPair = int(mo->getProperty("irPair"));
                        }
                    }
                }

                if (st.isParallel && (st.topCount == 0 || st.bottomCount == 0))
                {
                    // Auto-flatten degenerate parallel stage
                    const auto rem = (st.topCount > 0) ? st.topNodes : st.bottomNodes;
                    const int  cnt = (st.topCount > 0) ? st.topCount : st.bottomCount;
                    for (int r = 0; r < cnt; ++r)
                        parsed.insertSeriesAt(rem[static_cast<size_t>(r)], parsed.stageCount);
                }
                else if (st.topCount > 0)
                {
                    parsed.stages[static_cast<size_t>(parsed.stageCount++)] = st;
                }
            }
        }
    }
    else
    {
        // Auto-migrate legacy v1 format (preSplit / splitEnabled / pathA / pathB / postMerge)
        auto readSeries = [&](const char* key)
        {
            if (auto* arr = obj->getProperty(key).getArray())
            {
                for (const auto& item : *arr)
                {
                    const auto n = nodeFromKey(item.toString());
                    if (n != ChainNodeType::None)
                        parsed.insertSeriesAt(n, parsed.stageCount);
                }
            }
        };

        readSeries("preSplit");
        const bool split = static_cast<bool>(obj->getProperty("splitEnabled"));
        if (split)
        {
            ChainStage par;
            par.isParallel = true;
            if (auto* arr = obj->getProperty("pathA").getArray())
            {
                for (const auto& item : *arr)
                {
                    const auto n = nodeFromKey(item.toString());
                    if (n != ChainNodeType::None && !parsed.contains(n) && par.topCount < ChainStage::kMaxPerLane)
                        par.topNodes[static_cast<size_t>(par.topCount++)] = n;
                }
            }
            if (auto* arr = obj->getProperty("pathB").getArray())
            {
                for (const auto& item : *arr)
                {
                    const auto n = nodeFromKey(item.toString());
                    if (n != ChainNodeType::None && !parsed.contains(n) && !par.contains(n)
                        && par.bottomCount < ChainStage::kMaxPerLane)
                        par.bottomNodes[static_cast<size_t>(par.bottomCount++)] = n;
                }
            }
            if (par.topCount > 0 && par.bottomCount > 0 && parsed.stageCount < kMaxStages)
                parsed.stages[static_cast<size_t>(parsed.stageCount++)] = par;
            else
            {
                for (int i = 0; i < par.topCount; ++i)
                    parsed.insertSeriesAt(par.topNodes[static_cast<size_t>(i)], parsed.stageCount);
                for (int i = 0; i < par.bottomCount; ++i)
                    parsed.insertSeriesAt(par.bottomNodes[static_cast<size_t>(i)], parsed.stageCount);
            }
            readSeries("postMerge");
        }
    }

    if (parsed.totalNodeCount() == 0)
        return false;

    // Keep "pog" as the stable FX key. Fold the old default pair only when
    // doing so preserves routing. Custom splits and reordered pedals stay intact.
    int w = 0, lane = 0;
    bool bottom = false;
    if (parsed.findNode(ChainNodeType::Whammy, w, bottom, lane))
    {
        auto& stage = parsed.stages[static_cast<size_t>(w)];
        if (!parsed.contains(ChainNodeType::Pog))
            (bottom ? stage.bottomNodes : stage.topNodes)[static_cast<size_t>(lane)] = ChainNodeType::Pog;
        else if (w > 0 && !stage.isParallel && !parsed.stages[w - 1].isParallel
                 && parsed.stages[w - 1].topNodes[0] == ChainNodeType::Pog)
            parsed.removeNode(ChainNodeType::Whammy);
    }

    for (int i=0; i<16; ++i)
        if (parsed.contains(ChainNodeType(int(ChainNodeType::Extra)+i)) && parsed.kinds[i]==ChainNodeType::None)
            return false;
    // Existing user graphs can predate the combined limit. Preserve them on load.
    if (int(obj->getProperty("graphVersion")) >= 3 && parsed.totalNodeCount()>kMaxStages) return false;
    out = parsed;
    return true;
}

// =============================================================================
// SignalChainGraph
// =============================================================================
void SignalChainGraph::publishTopology(const ChainTopology& newTopology) noexcept
{
    uiTopology = newTopology;
    if (bindInstances) bindInstances(uiTopology);
    slots[writer] = uiTopology;
    // Release the finished write and acquire a slot no longer in use.
    writer = middle.exchange(writer | pending, std::memory_order_acq_rel) & ~pending;
}

bool SignalChainGraph::fetchForAudioThread(ChainTopology& outTopology) noexcept
{
    if ((middle.load(std::memory_order_acquire) & pending) == 0)
        return false;

    // Only this thread clears pending. A newer publication before the exchange
    // simply replaces the pending update. Hold reader until the next exchange.
    reader = middle.exchange(reader, std::memory_order_acq_rel) & ~pending;
    outTopology = slots[reader];
    return true;
}

} // namespace worship
