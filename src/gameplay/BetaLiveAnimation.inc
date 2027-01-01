// Included by AnimManager.cpp after CollectionPoseTemplates.inc. Do not unload
// PED.IFP while clumps, cutscenes or other templates can reference its storage.
#include <utility>
#include <vector>

static const char* GangRunClip(bool sprint)
{
    // Capture the engine association before the first live binding.
    static const auto original=aGang1Animations[ANIM_STD_RUN];
    if (!sprint) return original;
    static const auto name=RncPlugin::resolve<const char*(*)()>("GangSprint","Run");
    const auto* clip=name ? name() : nullptr;
    return clip && *clip ? clip : original;
}
namespace BetaAnimation {
struct PoseBinding { const char *block, *clip, *bone; };
static PoseBinding Binding()
{
    static const PoseBinding binding=[]() -> PoseBinding {
        for (const auto& r:ModData::Rows("outfits")) {
            if (r.size()!=4 || r[0]!="live-pose") continue;
            for (int i=1;i<=3;++i)
                if (r[i].empty() || r[i].size()>=24 ||
                    r[i].find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_")!=std::string::npos) return {};
            return {r[1].c_str(),r[2].c_str(),r[3].c_str()};
        }
        return {};
    }();
    return binding;
}
struct Choice {
    std::vector<KeyFrame> hand;
    bool sprint;
};
static Choice selected;
static bool changed, loaded;
static CAnimBlendHierarchy *fromRun, *toRun;
static CAnimBlendSequence* wrist;

// beta_teaser.hand_pose changes only these KR00 rotations. Use the same input
// parser as the Collection movement layers and the loader's quaternion sign.
static bool ReadHand(const char* root, Choice& choice)
{
    using namespace gta2k_animation;
    const auto binding=Binding();
    if (!binding.block) return false;
    std::ifstream input(std::filesystem::path(root) / "anim/ped.ifp", std::ios::binary | std::ios::ate);
    const auto length = input.tellg();
    if (length <= 0 || length > std::streamoff(MaxBytes)) return false;
    Bytes bytes(static_cast<size_t>(length));
    input.seekg(0);
    if (!input.read(reinterpret_cast<char*>(bytes.data()), bytes.size())) return false;
    try {
        const auto bank = Parse(bytes);
        if (bank.block != binding.block) return false;
        for (const auto& clip : bank.clips) {
            if (clip.name != binding.clip) continue;
            const auto& motion = clip.motion;
            ReadTracks(bytes, motion, true);
            auto at = ReadChunk(bytes, motion.body, motion.end, "INFO").end;
            while (at < motion.end) {
                const auto part = ReadChunk(bytes, at, motion.end, "CPAN");
                const auto track = ReadChunk(bytes, part.body, part.end, "ANIM");
                at = part.end;
                if (Name(bytes, track.body, 28) != binding.bone) continue;
                const auto keys = ReadChunk(bytes, track.end, part.end, "KR00");
                if (!keys.size || keys.size % 20 || keys.size / 20 > 4096) return false;
                choice.hand.resize(keys.size / 20);
                float previous = 0.0f;
                for (size_t i = 0; i < choice.hand.size(); ++i) {
                    float frame[5];
                    std::memcpy(frame, bytes.data() + keys.body + i * sizeof(frame), sizeof(frame));
                    auto& key = choice.hand[i];
                    key.rotation = CQuaternion(frame[0], frame[1], frame[2], frame[3]);
                    key.rotation.Invert();
                    key.deltaTime = frame[4] - previous;
                    previous = frame[4];
                }
                return true;
            }
        }
    } catch (const std::runtime_error&) {
        return false;
    }
    return false;
}

// Both installed cycles use the same 16 bone tracks in the same order. Keep
// node ownership, links, blend state, callbacks and actor-specific speed.
static void SwitchRun(CAnimBlendAssociation& run, bool playing)
{
    if (!fromRun || run.hierarchy != fromRun) return;
    for (int i = 0; i < run.numNodes; ++i) {
        auto& node = run.nodes[i];
        if (!node.sequence) continue;
        for (int j = 0; j < fromRun->numSequences; ++j) {
            if (node.sequence != &fromRun->sequences[j]) continue;
            node.sequence = &toRun->sequences[j];
            break;
        }
    }
    run.hierarchy = toRun;
    if (playing) {
        CAnimManager::UncompressAnimation(toRun);
        run.SetCurrentTime(run.currentTime * toRun->totalLength / fromRun->totalLength);
        run.timeStep = 0.0f;
    }
}

static bool Apply(const Choice& choice)
{
    const auto binding=Binding();
    if (!binding.block) return false;
    auto* block = CAnimManager::GetAnimationBlock(binding.block);
    if (!block) return false;
    auto* pose = CAnimManager::GetAnimation(binding.clip, block);
    auto* normal = CAnimManager::GetAnimation(GangRunClip(false), block);
    auto* fast = CAnimManager::GetAnimation(GangRunClip(true), block);
    if (!pose || !normal || !fast || normal->numSequences <= 0 ||
        normal->numSequences != fast->numSequences) return false;
    for (int i = 0; i < normal->numSequences; ++i) {
        const auto& a = normal->sequences[i];
        const auto& b = fast->sequences[i];
        if (std::strncmp(a.name, b.name, sizeof(a.name)) || a.type != b.type ||
            a.numFrames < 2 || b.numFrames < 2) return false;
    }
    auto* first = CAnimManager::GetAnimAssociation(ASSOCGRP_GANG1, ANIM_STD_RUN);
    auto* second = CAnimManager::GetAnimAssociation(ASSOCGRP_GANG2, ANIM_STD_RUN);
    for (auto* run : {first, second})
        if (!run || (run->hierarchy != normal && run->hierarchy != fast)) return false;

    CAnimBlendSequence* hand = nullptr;
    for (int i = 0; i < pose->numSequences; ++i)
        if (!CGeneral::faststricmp(pose->sequences[i].name, binding.bone)) hand = &pose->sequences[i];
    if (!hand || hand->type != CAnimBlendSequence::KF_ROT || hand->numFrames != int(choice.hand.size()))
        return false;
    CAnimManager::UncompressAnimation(normal);
    CAnimManager::UncompressAnimation(fast);
    CAnimManager::UncompressAnimation(pose);
    if (!hand->keyFrames || normal->totalLength <= 0.0f || fast->totalLength <= 0.0f) return false;
    for (int i = 0; i < hand->numFrames; ++i)
        if (std::fabs(hand->GetKeyFrame(i)->deltaTime - choice.hand[i].deltaTime) > 0.0001f) return false;
    for (int i = 0; i < hand->numFrames; ++i)
        hand->GetKeyFrame(i)->rotation = choice.hand[i].rotation;
    hand->RemoveQuaternionFlips();
    wrist = hand;
    fromRun = fast==normal ? nullptr : choice.sprint ? normal : fast;
    toRun = choice.sprint ? fast : normal;
    SwitchRun(*first, false);
    SwitchRun(*second, false);
    return true;
}

static void Unloading()
{
    loaded = false;
    fromRun = toRun = nullptr;
    wrist = nullptr;
}

static void Loaded()
{
    loaded = true;
    if (changed && !Apply(selected)) debug("Beta animation switch: incompatible loaded PED.IFP\n");
}
} // namespace BetaAnimation

bool BetaLiveSprint()
{
    static const bool initial = CollectionFeatures::FeatureEnabled("GangSprint");
    return BetaAnimation::changed ? BetaAnimation::selected.sprint : initial;
}

bool BetaLiveAnimation(const char* root, bool enabled)
{
    using namespace BetaAnimation;
    if (!root || !*root || !CollectionFeatures::SessionPolicy("LiveAnimation")) return false;
    Choice pending;
    pending.sprint = enabled && CollectionFeatures::FeatureEnabled("GangSprint");
    if (!ReadHand(root, pending) || (loaded && !Apply(pending))) return false;
    // At the title menu there may be no PED block yet. Retain the validated
    // rotation keys, not a path into the launcher's temporary staging directory.
    selected = std::move(pending);
    changed = true;
    return true;
}

void BetaLiveAssociation(CAnimBlendAssociation& association)
{
    using namespace BetaAnimation;
    if (!changed) return;
    if (association.animId == ANIM_STD_RUN) {
        SwitchRun(association, true);
    } else if (wrist) {
        // An existing shot may be interpolating between the updated keys.
        for (int i = 0; i < association.numNodes; ++i) {
            auto& node = association.nodes[i];
            if (node.sequence == wrist && node.frameA >= 0 && node.frameB >= 0)
                node.CalcDeltas();
        }
    }
}

bool BetaLiveAnimationMatches(bool enabled)
{
    using namespace BetaAnimation;
    const bool sprint = enabled && CollectionFeatures::FeatureEnabled("GangSprint");
    if (!loaded || !changed || !wrist || !wrist->keyFrames || BetaLiveSprint() != sprint) return false;
    const auto binding=Binding();
    if (!binding.block) return false;
    auto* block = CAnimManager::GetAnimationBlock(binding.block);
    if (!block) return false;
    auto* cycle = CAnimManager::GetAnimation(GangRunClip(sprint), block);
    if (!cycle) return false;
    for (auto group : {ASSOCGRP_GANG1, ASSOCGRP_GANG2}) {
        auto* run = CAnimManager::GetAnimAssociation(group, ANIM_STD_RUN);
        if (!run || run->hierarchy != cycle) return false;
        bool bound = false;
        for (int i = 0; i < run->numNodes; ++i) {
            auto* sequence = run->nodes[i].sequence;
            if (!sequence) continue;
            int j = 0;
            while (j < cycle->numSequences && sequence != &cycle->sequences[j]) ++j;
            if (j == cycle->numSequences) return false;
            bound = true;
        }
        if (!bound) return false;
    }
    if (wrist->numFrames != int(selected.hand.size())) return false;
    for (int i = 0; i < wrist->numFrames; ++i) {
        const auto& actual = wrist->GetKeyFrame(i)->rotation;
        auto expected = selected.hand[i].rotation;
        if (DotProduct(actual, expected) < 0.0f) expected = -expected;
        if (actual.x != expected.x || actual.y != expected.y ||
            actual.z != expected.z || actual.w != expected.w) return false;
    }
    return true;
}
