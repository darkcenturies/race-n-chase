"""Use the staged Story artwork only for a named loading-screen request."""

from pathlib import Path


def install(source, edit):
    header = Path(__file__).with_name("StoryLoadingSwitch.h")
    (source / "src/core" / header.name).write_bytes(header.read_bytes())
    main = "core/main.cpp"
    edit(main, '#include "RwHelper.h"', '#include "RwHelper.h"\n#include "StoryLoadingSwitch.h"')
    edit(main, """txd = CTxdStore::GetSlot(splashTxdId)->texDict;
	if(txd)""", """const bool storyPicture = CollectionFeatures::BetaStory() && StoryLoadingSwitch::Numbered(name);
	txd = CTxdStore::GetSlot(splashTxdId)->texDict;
	if(txd && !(storyPicture && StoryLoadingSwitch::refresh))""")
    # The filename overload loops until open succeeds. Open the optional
    # file once ourselves and preserve the pinned loader as a fallback.
    anchor = "CTxdStore::RemoveTxd(splashTxdId);"
    edit(main, anchor, anchor + """
		bool alternate = false;
		if(storyPicture && !StoryLoadingSwitch::alternate.empty()){
			const auto path = (StoryLoadingSwitch::alternate / filename).u8string();
			if(auto* stream = RwStreamOpen(rwSTREAMFILENAME, rwSTREAMREAD, path.c_str())){
				alternate = CTxdStore::LoadTxd(splashTxdId, stream);
				RwStreamClose(stream, nil);
			}
		}
		if(!alternate){""")
    edit(main, "CTxdStore::AddRef(splashTxdId);", """}
		CTxdStore::AddRef(splashTxdId);""")
    edit(main, "splash.SetTexture(name);", """if(storyPicture){
			// A warm Story launch shuffles the blue files by renaming
			// them. Each dictionary still holds its original texture name.
			const bool blue = alternate != StoryLoadingSwitch::BlueAtLaunch();
			auto* bank = CTxdStore::GetSlot(splashTxdId)->texDict;
			auto* art = blue && bank ? GetFirstTexture(bank) : nil;
			splash.SetTexture(art ? RwTextureGetName(art) : name);
			StoryLoadingSwitch::lastLoaded = splash.m_pTexture ? int(blue) : -1;
			StoryLoadingSwitch::refresh = false;
		}else
			splash.SetTexture(name);""")
