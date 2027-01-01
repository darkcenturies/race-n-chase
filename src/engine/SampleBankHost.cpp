#include "VehicleDynamics.h"
#include "common.h"
#include "CollectionFeatures.h"
#include "SampleBankHost.h"
#include "SampleBankService.h"
#include "CampaignService.h"
#include "Re3ModApi.h"
#include "sampman.h"
#include "Upstate.h"
#include <array>
#include <fstream>
#include <vector>
#include <utility>
extern "C" const Re3ModApi* Re3GetModApi(uint32_t) noexcept;
namespace {
constexpr unsigned TyreSamples = 3;
constexpr unsigned WeaponSamples = 2;
static_assert(TOTAL_NEW_AUDIO_SAMPLES == TyreSamples + WeaponSamples + VehicleAudio::Count, "Pinned extra sample layout");
static_assert(SFX_ALPHA_MINIGUN == NEW_SAMPLEBANK_START + TyreSamples, "Pinned weapon sample IDs");
std::vector<uint8_t> bytes;std::array<Re3SampleDescription,TOTAL_NEW_AUDIO_SAMPLES> samples{};
const Re3SampleBankService* Service(){const auto* h=Re3GetModApi(1);if(!h||!h->service)return nullptr;const auto* c=static_cast<const Re3CampaignService*>(h->service("gta2k-campaign",1));if(!c||c->size<RE3_CAMPAIGN_BYTES_THROUGH(sample_bank)||!c->sample_bank)return nullptr;const auto* a=c->sample_bank;return a->size>=sizeof(*a)&&a->version==1&&a->bytes&&a->sample&&a->copy?a:nullptr;}
}
void Re3SampleBankLoad(tSample* output) {
    Re3SampleBankRelease();
    if (!output) return;
    for (unsigned i = 0; i < samples.size(); ++i)
        output[NEW_SAMPLEBANK_START + i] = {0, 0, 32000, 0, -1};

    const auto valid = [](const Re3SampleDescription& sample, uint32_t size) {
        return !((sample.offset | sample.bytes | sample.loop_start) & 1) && sample.bytes &&
               uint64_t(sample.offset) + sample.bytes <= size &&
               sample.frequency >= 1000 && sample.frequency <= 192000 &&
               sample.loop_start <= sample.bytes &&
               (sample.loop_end == -1 ||
                (sample.loop_end >= 0 && uint32_t(sample.loop_end) <= sample.bytes &&
                 uint32_t(sample.loop_end) > sample.loop_start && !(sample.loop_end & 1)));
    };
    const auto publish = [&](unsigned first, const auto& descriptions, const std::vector<uint8_t>& data) {
        const auto base = uint32_t(bytes.size());
        bytes.insert(bytes.end(), data.begin(), data.end());
        for (unsigned i = 0; i < descriptions.size(); ++i) {
            auto& sample = samples[first + i];
            sample = descriptions[i];
            sample.offset += base;
            output[NEW_SAMPLEBANK_START + first + i] =
                {sample.offset, sample.bytes, sample.frequency, sample.loop_start, sample.loop_end};
        }
    };

    if (CollectionFeatures::VehicleDynamicsAvailable()) {
        for(unsigned i=0; i<VehicleAudio::Count; ++i) {
            const auto pcm = VehicleAudio::Render(VehicleAudio::Voice(i));
            const auto* start = reinterpret_cast<const uint8_t*>(pcm.data());
            const uint32_t size = uint32_t(pcm.size()*sizeof(int16_t));
            const std::array<Re3SampleDescription,1> record{{{0,size,VehicleAudio::Rate,0,-1}}};
            publish(SFX_DYNAMICS-NEW_SAMPLEBANK_START+i, record, std::vector<uint8_t>(start,start+size));
        }
    }
    try {
        if (const auto* api = Service()) {
            const auto size = api->bytes(api->user);
            if (size && size <= 16 * 1024 * 1024 && !(size & 1)) {
                std::array<Re3SampleDescription, TyreSamples> descriptors{};
                bool ready = true;
                for (unsigned i = 0; i < descriptors.size(); ++i)
                    ready = ready && api->sample(api->user, i, &descriptors[i]) && valid(descriptors[i], size);
                if (ready) {
                    std::vector<uint8_t> data(size);
                    if (api->copy(api->user, 0, data.data(), size)) publish(0, descriptors, data);
                }
            }
        }
    } catch (...) {
        // A missing or corrupt tyre bank must not prevent loading weapon audio.
    }

    try {
        const auto stem=ModData::AssetName("WeaponSamples");
        if (!*stem) return;
        const auto bank=std::string("audio/")+stem;
        std::ifstream table(Gta2kUpstateFile((bank+".sdt").c_str()), std::ios::binary);
        std::ifstream raw(Gta2kUpstateFile((bank+".raw").c_str()), std::ios::binary | std::ios::ate);
        if (!table || !raw) return;
        const auto length = raw.tellg();
        if (length <= 0 || length > 1024 * 1024 || (uint32_t(length) & 1)) return;

        std::array<Re3SampleDescription, WeaponSamples> descriptors{};
        for (auto& sample : descriptors) {
            std::array<uint8_t, 20> record{};
            if (!table.read(reinterpret_cast<char*>(record.data()), record.size())) return;
            const auto field = [&record](unsigned offset) {
                return uint32_t(record[offset]) | uint32_t(record[offset+1]) << 8 |
                       uint32_t(record[offset+2]) << 16 | uint32_t(record[offset+3]) << 24;
            };
            sample = {field(0), field(4), field(8), field(12), int32_t(field(16))};
            if (!valid(sample, uint32_t(length))) return;
        }
        if (table.peek() != std::char_traits<char>::eof()) return;
        std::vector<uint8_t> data(static_cast<size_t>(length));
        raw.seekg(0);
        if (raw.read(reinterpret_cast<char*>(data.data()), static_cast<std::streamsize>(data.size())))
            publish(TyreSamples, descriptors, data);
    } catch (...) {
        // Suppressed fire remains silent if its audio assets are unavailable.
    }
}

uintptr_t Re3SampleBankAddress(uint32_t sample) noexcept {
    if (sample >= SFX_ALPHA_MINIGUN && sample < SFX_DYNAMICS && !CollectionFeatures::WeaponEffects()) return 0;
    if (sample < NEW_SAMPLEBANK_START || sample >= TOTAL_AUDIO_SAMPLES) return 0;
    const auto& entry = samples[sample - NEW_SAMPLEBANK_START];
    if (!entry.bytes || uint64_t(entry.offset) + entry.bytes > bytes.size()) return 0;
    return reinterpret_cast<uintptr_t>(bytes.data() + entry.offset);
}

void Re3SampleBankRelease() {
    bytes.clear();
    samples = {};
}
