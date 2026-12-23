"""Install Story credits and bind the ending to the native stream and roll."""
import argparse
from hashlib import sha256
from pathlib import Path

from tools.collection import story_switch

ID = "beta-credits"
NAME = "Beta Credits"
VOICE = Path(__file__).resolve().parents[2] / "assets/editions/iii-beta/credits/Maria.wav"


def install(root):
    voice = VOICE.read_bytes()
    if sha256(voice).hexdigest() != "29f36c11766fd2cbdc131a88f270f9c5f2b27ded4ba697269e978844c8b9699c":
        raise ValueError("Restore the reviewed credits WAV from Git LFS")
    join = VOICE.with_name("Dollars.wav").read_bytes()
    if sha256(join).hexdigest() != "367319b4de1e9b15b50eed69c104c28a5dd1e2e4d3d0edc5fb93556c701ab243":
        raise ValueError("Restore the reviewed credits join from Git LFS")
    story_switch.install(root, ID, NAME, {"Maria.wav": voice, "Dollars.wav": join})


def bind(edit):
    stream = "audio/oal/stream.cpp"
    mix = Path(__file__).with_name("BetaEndingVoice.inc").read_text(encoding="ascii")
    anchor = "class CMP3File : public IDecoder\n{"
    edit(stream, anchor, mix + "\n" + anchor + "\n\tBetaEndingVoice ending;")
    anchor = "CMP3File(const char *path) :"
    edit(stream, anchor, anchor + "\n\t\tending(path),")
    anchor = "if (err != MPG123_OK && err != MPG123_DONE) return 0;"
    edit(stream, anchor, anchor + """
        if (ending.Loaded() && GetChannels() == 2 && GetSampleRate() == 44100) {
            const int frames = int(size / (2 * sizeof(int16)));
            ending.Mix(static_cast<int16*>(buffer), frames, int64(mpg123_tell(m_pMH)) - frames);
        }""")
    path = "renderer/Credits.cpp"
    code = Path(__file__).with_name("BetaCredits.inc").read_text(encoding="ascii")
    edit(path, '#include "Credits.h"', '#include "Credits.h"\n' + code)
    anchor = "CreditsStartTime = CTimer::GetTimeInMilliseconds();"
    edit(path, anchor, anchor + "\n\tBetaCredits::inserted = CollectionFeatures::BetaCredits();")
    anchor = "CFont::SetFontStyle(FONT_HEADING);"
    edit(path, anchor, anchor + "\n\tif (CollectionFeatures::BetaStory()) BetaCredits::Team(lineoffset, scrolloffset);")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("collection", type=Path)
    install(parser.parse_args().collection)
