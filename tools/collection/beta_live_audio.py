"""Install the Beta profile's live audio adapter after Collection sound support."""
from pathlib import Path

from .prepare_re3 import replace_once


def patch(engine: Path) -> None:
    audio = engine / "src/audio"
    header = audio / "sampman.h"
    banks = audio / "CollectionSoundBanks.inc"
    manager = audio / "sampman_oal.cpp"

    api = header.read_text(encoding="latin-1")
    api = replace_once(api, "#pragma once", """#pragma once
#if defined(INTEGRATED_BETA) && defined(AUDIO_OAL)
#include <string>
bool BetaLiveAudio(const std::string& id, bool enabled, const char* stagedRoot);
#endif""")

    # Both profiles use only the ordinary SDT/RAW bank. LibertyEx is a separate
    # GTA 2000 tyre bank and must never be required by a Beta on-switch.
    bank = banks.read_text(encoding="latin-1")
    bank = replace_once(bank, 'const auto folder = std::filesystem::path(root) / "collection-live/world-sounds";',
        """const bool beta = CollectionFeatures::LinkedBeta();
    const auto folder = std::filesystem::path(root) /
        (beta ? "collection-live/pack-beta-sounds" : "collection-live/world-sounds");""")
    bank = replace_once(bank, "if (enabled) {", "if (enabled && !beta) {")
    bank = replace_once(bank, "enabled ? tyres[i]", "(enabled && !beta) ? tyres[i]")

    source = manager.read_text(encoding="latin-1")
    anchor = "static bool\nOpenStreamedSound(CStream *stream, uint32 nFile)\n{"
    source = replace_once(source, anchor, '#include "BetaLiveAudio.inc"\n\n' + anchor + """
    if (const char* chosen = BetaAudio::Selected(nFile))
        return stream->Open(chosen, GetStreamedSampleRate(nFile));""")
    header.write_bytes(api.encode("latin-1"))
    banks.write_bytes(bank.encode("latin-1"))
    manager.write_bytes(source.encode("latin-1"))
    adapter = Path(__file__).with_name("BetaLiveAudio.inc")
    (audio / adapter.name).write_bytes(adapter.read_bytes())
