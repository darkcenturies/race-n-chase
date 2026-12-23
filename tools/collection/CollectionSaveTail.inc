    // Keep new classic files readable by engines with a 55K work buffer.
    // The old unsigned subtraction wrapped when the records filled the slot.
    const uint32 target = align4bytes(SIZE_OF_ONE_GAME_IN_BYTES - sizeof(uint32));
    if (totalSize > target) return false;
    const uint32 limit = Gta2kWorldEnabled() ? sizeof(work_buff) : 55000u;
    memset(work_buff, 0, sizeof(work_buff));
    while (totalSize < target) {
        size = target - totalSize;
        if (size > limit) size = limit;
        if (!PcSaveHelper.PcClassSaveRoutine(file, work_buff, size)) return false;
        totalSize += size;
    }
    // SaveSlot owns the descriptor on every exit, including failed writes.
    return CFileMgr::Write(file, (const char*)&CheckSum, sizeof(CheckSum)) == sizeof(CheckSum)
        && !CFileMgr::GetErrorReadWrite(file);
