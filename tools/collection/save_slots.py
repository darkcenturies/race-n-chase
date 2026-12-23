"""Install checked PC slot I/O after the Extended and Hezkore sources merge."""

from tools.collection.build import SOURCE
from tools.collection.prepare_re3 import replace_once


def section(text, start, end, replacement):
    first = text.index(start)
    last = text.index(end, first)
    return replace_once(text, text[first:last], replacement)


def patch(engine):
    save = engine / "src/save"
    pc = save / "PCSave.cpp"
    text = pc.read_text(encoding="latin-1")
    text = section(text, "void\nC_PcSave::SetSaveDirectory", "void\nC_PcSave::PopulateSlotInfo",
                   '#include "CollectionSave.inc"\n\n')
    text = section(text, "#ifdef FIX_BUGS\n\t\tchar savename", "\t\tstruct {",
                   "\t\tchar savename[sizeof(LoadFileName)];\n")
    text = section(text, "\t\t} header;", "\t\t\tif (strncmp", """\
        } header{};
        if (!SlotPath(i, savename)) continue;
        int file = CFileMgr::OpenFile(savename, "rb");
        if (file == 0) {
            // Unreadable slots must not be offered as free.
            const DWORD attributes = GetFileAttributesA(savename);
            const DWORD error = GetLastError();
            if (attributes != INVALID_FILE_ATTRIBUTES ||
                (error != ERROR_FILE_NOT_FOUND && error != ERROR_PATH_NOT_FOUND)) {
                CMessages::InsertNumberInString(TheText.Get("FEC_LUN"), i + 1, -1, -1, -1, -1, -1, SlotFileName[i]);
                Slots[i + 1] = SLOT_CORRUPTED;
            }
            continue;
        } else {
            if (CFileMgr::Read(file, (char*)&header, sizeof(header)) != sizeof(header)) {
                CFileMgr::CloseFile(file);
                CMessages::InsertNumberInString(TheText.Get("FEC_SLC"), i + 1, -1, -1, -1, -1, -1, SlotFileName[i]);
                Slots[i + 1] = SLOT_CORRUPTED;
                continue;
            }
""")
    text = replace_once(text, "default: assert(0);", "default: continue; // Missing date on an imported save.")
    pc.write_text(text, encoding="latin-1")

    storage = save / "GenericGameStorage.cpp"
    text = storage.read_text(encoding="latin-1")
    text = replace_once(text, "wchar saveName[24];", "wchar saveName[24]{};")
    text = section(text, "\t// sure just write garbage", "\n}\n\nbool\nGenericLoad()",
                   '#include "CollectionSaveTail.inc"\n')
    text = section(text, "void\nMakeValidSaveName(", "wchar *\nGetSavedGameDateAndTime", "")
    text = section(text, "bool\nCheckDataNotCorrupt(", "bool\nRestoreForStartLoad()", "")
    text = replace_once(text, "bool\nReadInSizeofSaveFileBuffer(int32 &file, uint32 &size)",
                        "bool CollectionVerifySave(int file, eLevelName *level);\n\n"
                        "bool\nReadInSizeofSaveFileBuffer(int32 &file, uint32 &size)")
    # Recheck the opened file before deserializing. The menu may have inspected
    # a different file if the player replaced the slot during the transition.
    text = replace_once(text, """\
\tCFileMgr::Read(file, (const char*)&size, sizeof(size));
\tif (CFileMgr::GetErrorReadWrite(file)) {""", """\
    if (!CollectionVerifySave(file, nullptr) || CFileMgr::Seek(file, 0, SEEK_SET) ||
        CFileMgr::Read(file, (char*)&size, sizeof(size)) != sizeof(size)) {""")
    text = replace_once(text, "\tReadDataFromFile(file, buf, sizeof(buf));",
                        """\
    if (!CollectionVerifySave(file, nullptr) || CFileMgr::Seek(file, 0, SEEK_SET)) {
        PcSaveHelper.nErrorCode = SAVESTATUS_ERR_LOAD_READ;
        CloseFile(file);
        return false;
    }
    if (!ReadDataFromFile(file, buf, sizeof(buf))) return false;""")
    text = replace_once(text, "DisplaySaveResult(res, CStats::LastMissionPassedName);\n\treturn true;",
                        "DisplaySaveResult(res, CStats::LastMissionPassedName);\n\treturn res != 0;")
    storage.write_text(text, encoding="latin-1")
    for name in ("CollectionSave.inc", "CollectionSaveTail.inc"):
        (save / name).write_bytes((SOURCE / name).read_bytes())
