"""Pinned native loader repairs shared by the clean and legacy builders."""


def text_handler(source):
    source='#include "NativeTextBridge.h"\n'+source if '#include "NativeTextBridge.h"' not in source else source
    # The helper needs the existing native plugin and FXT parser declarations.
    source=source.replace('#include "NativeTextBridge.h"\n','')
    source=source.replace('using namespace modloader;','using namespace modloader;\n#include "NativeTextBridge.h"',1)
    for before,after in [
        ('        modloader::fxt_manager fxt;', '        Re3NativeTextBridge nativeText;\n        modloader::fxt_manager fxt;'),
        ('    if (loader->game_id == MODLOADER_GAME_RE3)\n    {','    if (loader->game_id == MODLOADER_GAME_RE3)\n    {\n        if(!nativeText.Start())return false;'),
        ('bool TextPlugin::OnShutdown()\n{','bool TextPlugin::OnShutdown()\n{\n    if(modloader_re3 && !nativeText.Stop())return false;'),
        ('        auto table = (uint32_t)(file.behaviour & hash_mask);','        if(modloader_re3)return nativeText.Install(file);\n        auto table = (uint32_t)(file.behaviour & hash_mask);'),
        ('        // Simply remove it from the fxt manager table','        if(modloader_re3)return nativeText.Uninstall(file);\n        // Simply remove it from the fxt manager table')]:
        if after not in source:
            if source.count(before)!=1:raise ValueError('Pinned native FXT adapter differs')
            source=source.replace(before,after)
    marker='void TextPlugin::ReloadGXT()\n{\n'
    addition='''    // Native re3 uses callbacks; retail x86 addresses are invalid here.
    if (modloader_re3 || modloader_reVC)
    {
        if (loader->has_game_started)
        {
            using Reload = void (*)();
            auto reload = reinterpret_cast<Reload>(GetProcAddress(GetModuleHandleW(nullptr), "Re3ExtendedReloadText"));
            if (reload) reload();
            else Log("Native host does not expose text reload; restart to apply changed GXT.");
        }
        return;
    }
'''
    if addition not in source:
        if source.count(marker)!=1:raise ValueError('Pinned native text reload differs')
        source=source.replace(marker,marker+addition)
    old='        this->gxt.erase(file.hash);\n        this->ReloadGXT();'
    new='''        auto current = this->gxt.find(file.hash);
        if (current != this->gxt.end() && current->second == &file)
        {
            this->gxt.erase(current);
            this->ReloadGXT();
        }'''
    if new not in source:
        if source.count(old)!=1:raise ValueError('Pinned native text uninstall differs')
        source=source.replace(old,new)
    return source


def stream_handler(source):
    marker='        // Check for forced player clothing items\n'
    addition='''        // A loose basename must fit the native IMG directory entry, including NUL.
        if (strlen(file.filename()) >= sizeof(DirectoryInfo{}.m_szFileName))
        {
            Log("Skipping world streaming for \\"%s\\": filename exceeds the 23-character IMG limit.", file.filedir());
            return MODLOADER_BEHAVIOUR_NO;
        }

'''
    if addition not in source:
        if source.count(marker)!=1:raise ValueError('Pinned native streaming filename guard differs')
        source=source.replace(marker,addition+marker)
    return source
