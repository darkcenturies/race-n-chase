"""Use the common ordered replay cache in hosted Vulkan's fenced frame slots."""


def _one(text, old, new):
    if text.count(old) != 1:
        raise ValueError(f"Unexpected hosted replay anchor {old!r}")
    return text.replace(old, new)


def adapt(batch, submit, commands):
    # The table path uses a full back-buffer viewport and rejects other
    # targets, stencil, depth bias and nonstandard depth tests before queuing.
    # A back-buffer change destroys the pool and clears both replay caches.
    for guard in ("currentTarget || ConsoleMath() || InPicture()", "!BatchViewport()",
                  "s.stencil || !s.depthTest", "s.depthBias ||", "f.segments.clear();",
                  "f.indirect()->commands[id]=", '#include "commands.inc"'):
        if guard not in submit:
            raise ValueError(f"Check hosted replay eligibility: {guard}")
    batch = _one(batch, "std::vector<Segment> segments;\n    unsigned next=0;",
                 "rnc::replay::Cache<Segment,LIMIT> segments;")
    submit = _one(submit, "        f.next=0;\n", "")
    submit = _one(submit, "    f.next=0;", "    f.segments.restart();")
    if "f.poses.open(512*RWVK_MESH_BONE_ROWS*16," not in batch:
        raise ValueError("Check hosted bone palette capacity")
    batch = _one(batch, "unsigned skins=0;", """unsigned skins=0;
    rnc::replay::Palette<RWVK_MESH_BONE_ROWS*16,512> palette;""")
    submit = _one(submit, "    f.skins=0;", "    f.skins=0;\n    f.palette.restart();")
    submit = _one(submit, " || f.skins>=512", "")
    submit = _one(submit, "    if(!pipe) return false;", """    if(!pipe) return false;
    unsigned pose=0;
    if(skin && !f.palette.append(f.poses.p,draw.bones,pose)) return false;""")
    submit = _one(submit, """        model.lo[3]=float(f.skins);
        memcpy(static_cast<unsigned char*>(f.poses.p)+f.skins*RWVK_MESH_BONE_ROWS*16,
               draw.bones,RWVK_MESH_BONE_ROWS*16);""", "        model.lo[3]=float(pose);")
    commands = _one(commands, "void emitRuns(VkCommandBuffer cmd, Frame &f)",
                    "void emitRuns(VkCommandBuffer cmd, Frame &f, size_t first, size_t end)")
    commands = _one(commands, "for (const Run &run:m.runs) {",
                    "for (size_t i=first;i<end;++i) {\n        const Run &run=m.runs[i];")
    # Keep upstream's run equality test, applied to one pair at a time.
    commands = _one(commands, """bool sameRuns(const std::vector<Run> &a,const std::vector<Run> &b) {
    if(a.size()!=b.size()) return false;
    for(size_t i=0;i<a.size();++i) {""", """bool sameRun(const Run &left,const Run &right) {
    {""")
    start = commands.index("bool sameRun(")
    end = commands.index("bool record(", start)
    comparison = commands[start:end]
    for field in ("skin", "count", "first", "depthWrite", "depthOp", "cullDisabled", "cullMode", "winding"):
        if "." + field not in comparison:
            raise ValueError(f"Check hosted replay state: {field}")
    commands = _one(commands, comparison, comparison.replace("a[i]", "left").replace("b[i]", "right"))
    commands = _one(commands, "bool record(Segment &segment, Frame &f)",
                    "bool record(Segment &segment, Frame &f, size_t first, size_t end)")
    commands = _one(commands, "emitRuns(segment.cmd,f);", "emitRuns(segment.cmd,f,first,end);")
    start = commands.index("    const unsigned draws=f.submitted-m.runs.front().first;")
    end = commands.index("    m.runs.clear();", start)
    old = commands[start:end]
    if "sameRuns(seg.key,m.runs)" not in old or "if(!executed) emitRuns(cmd,f);" not in old:
        raise ValueError("Check hosted secondary submission")
    commands = _one(commands, old, """    size_t covered=0;
    if(batchCommands) {
        covered=f.segments.submit(m.runs,12,
            [](Segment &seg) -> std::vector<Run>& { return seg.key; },sameRun,
            [&](Segment &seg,size_t first,size_t end) { return record(seg,f,first,end); },
            [&](Segment &seg,bool hit,unsigned draws) {
                vkCmdExecuteCommands(cmd,1,&seg.cmd);
                if(hit) m.replayed+=draws;
                else ++m.recorded;
            });
    }
    if(covered<m.runs.size()) emitRuns(cmd,f,covered,m.runs.size());
""")
    return batch, submit, commands
