// Included by the native OpenAL sample manager.
#ifndef OPUS_SFX
#include <array>
#include <filesystem>
#include <memory>

static bool CollectionReadSamples(FILE* table, FILE* audio, tSample* samples, size_t count, long& size)
{
    if (!table || !audio || fseek(audio, 0, SEEK_END) != 0) return false;
    size = ftell(audio);
    if (size <= 0 || fseek(audio, 0, SEEK_SET) != 0 ||
        fread(samples, sizeof(tSample), count, table) != count || fgetc(table) != EOF) return false;
    for (size_t i = 0; i < count; ++i) {
        const auto& sample = samples[i];
        if (uint64(sample.nOffset) + sample.nSize > uint64(size)) return false;
    }
    return true;
}

bool cSampleManager::ReloadCollectionSoundBanks(bool enabled)
{
    const wchar_t* root = _wgetenv(L"GTA_COLLECTION_MOD_MENU");
    if (!root || !fpSampleDataHandle) return false;
    const bool beta = CollectionFeatures::SessionPolicy("SoundBanks");
    const auto& owner = ModData::MenuOwner(beta ? "sounds" : "world-sounds");
    if (owner.empty()) return false;
    const auto folder = std::filesystem::path(root) / "collection-live" / owner;
    const std::string variant = enabled ? "on-" : "off-";
    auto open = [&](const std::string& file) {
        return std::unique_ptr<FILE, decltype(&fclose)>(_wfopen((folder / file).c_str(), L"rb"), fclose);
    };
    auto table = open(variant + "sfx.sdt");
    auto audio = open(variant + "sfx.raw");
    std::array<tSample, NEW_SAMPLEBANK_START> stock{};
    long dataSize;
    if (!CollectionReadSamples(table.get(), audio.get(), stock.data(), stock.size(), dataSize)) return false;
    const auto begin = stock[BankStartOffset[SFX_BANK_0]].nOffset;
    const auto ped = stock[BankStartOffset[SFX_BANK_PED_COMMENTS]].nOffset;
    if (ped <= begin || fseek(audio.get(), begin, SEEK_SET) != 0) return false;
    for (size_t i = BankStartOffset[SFX_BANK_PED_COMMENTS]; i < stock.size(); ++i)
        if (stock[i].nSize > PED_BLOCKSIZE) return false;
    std::unique_ptr<void, decltype(&free)> data(malloc(ped - begin), free);
    if (!data || fread(data.get(), 1, ped - begin, audio.get()) != ped - begin) return false;

    std::array<tSample, 3> tyres{};
    std::vector<uint8> nextTyres;
    if (enabled && !beta) {
        auto descriptors = open("on-LibertyEx.SDT");
        auto pcm = open("on-LibertyEx.RAW");
        long count;
        if (!CollectionReadSamples(descriptors.get(), pcm.get(), tyres.data(), tyres.size(), count) || count > 16 * 1024 * 1024)
            return false;
        nextTyres.resize(count);
        if (fread(nextTyres.data(), 1, count, pcm.get()) != size_t(count)) return false;
    }
    // Existing channels can retain a pointer into the old PCM bank. Stop only
    // effects. Music and other streamed audio use independent OpenAL sources.
    for (auto& channel : aChannel) channel.Stop();
    std::copy(stock.begin(), stock.end(), m_aSamples);
    for (size_t i = 0; i < tyres.size(); ++i)
        m_aSamples[NEW_SAMPLEBANK_START + i] = (enabled && !beta) ? tyres[i] : tSample{0, 0, 32000, 0, -1};
    collectionTyreSamples = std::move(nextTyres);
    collectionSoundBanksChanged = true;
    fclose(fpSampleDataHandle);
    fpSampleDataHandle = audio.release();
    free(reinterpret_cast<void*>(nSampleBankMemoryStartAddress[SFX_BANK_0]));
    nSampleBankMemoryStartAddress[SFX_BANK_0] = reinterpret_cast<uintptr>(data.release());
    nSampleBankDiscStartOffset[SFX_BANK_0] = begin;
    nSampleBankDiscStartOffset[SFX_BANK_PED_COMMENTS] = ped;
    nSampleBankSize[SFX_BANK_0] = ped - begin;
    nSampleBankSize[SFX_BANK_PED_COMMENTS] = dataSize - ped;
    std::fill(std::begin(nPedSlotSfx), std::end(nPedSlotSfx), NO_SAMPLE);
    std::fill(std::begin(nPedSlotSfxAddr), std::end(nPedSlotSfxAddr), 0);
    nCurrentPedSlot = 0;
    return true;
}
#else
bool cSampleManager::ReloadCollectionSoundBanks(bool) { return false; }
#endif
