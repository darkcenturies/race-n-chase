// Optional companion to the original runtime GL3 shader. Use its reflected
// uniform layout and exact shader body. Unsupported declarations stay direct.
static bool rncProgramSource(const VkShaderData& sd,const char** vertex,const char** fragment,
                             std::string& vs,std::string& fs) {
    if (!vertex[0] || !vertex[1] || !vertex[2] || vertex[3] ||
        !fragment[0] || !fragment[1] || !fragment[2] || fragment[3] ||
        strcmp(vertex[0],shaderDecl) || strcmp(fragment[0],shaderDecl) ||
        strcmp(vertex[1],header_vert_src) || strcmp(fragment[1],header_frag_src) ||
        sd.intIndices || sd.numTexStages!=1 || !sd.blockSize || sd.blockSize>928 ||
        sd.inputMask&~0x7fu) return false;

    const std::string body=vertex[2], pixel=fragment[2];
    if (body.find("VSIN(ATTRIB_POS)")==std::string::npos ||
        pixel.find("uniform sampler2D tex0;")==std::string::npos) return false;
    for (auto unsupported:{"in_indices","in_weights","in_tex1","gl_Instance","gl_Vertex","gl_Draw",
                           "gl_Primitive","gl_Base","gl_View","layout(","#extension","tex1","imageStore",
                           "uniform int","uniform uint","uniform ivec","uniform uvec","uniform bool"})
        if (body.find(unsupported)!=std::string::npos || pixel.find(unsupported)!=std::string::npos) return false;

    auto entries=sd.entries;
    std::sort(entries.begin(),entries.end(),[](const GenericEntry& a,const GenericEntry& b){return a.offset<b.offset;});
    unsigned used=0;
    std::string fields,aliases;
    auto pad=[&](unsigned end) {
        if (used<end) fields+="vec4 rncPad"+std::to_string(used)+"["+std::to_string((end-used)/16)+"];\n";
        used=end;
    };
    for (auto& e:entries) {
        if (e.offset%16 || e.offset<used || (e.elemSize!=16 && e.elemSize!=64) ||
            !e.count || (e.count>1 && e.stride!=e.elemSize) || e.offset>928 ||
            e.count>(928-e.offset)/e.elemSize) return false;
        pad(e.offset);
        fields+=e.elemSize==64 ? "mat4 " : "vec4 ";
        fields+=e.name;
        if (e.count>1) fields+="["+std::to_string(e.count)+"]";
        fields+=";\n";
        aliases+=std::string("#define ")+e.name+" rncData[rncId]."+e.name+"\n";
        used+=e.elemSize*e.count;
    }
    pad(928);
    const auto block="struct RncModel {\n"+fields+"uvec4 rncExtra; };\n"
        "layout(std140,set=0,binding=0) readonly buffer RncModels { RncModel rncData[]; };\n"+aliases;
    auto make=[&](bool vert,const char** source,std::string& s) {
        s=shaderDecl;
        if (!vert) s+="#extension GL_EXT_nonuniform_qualifier : require\n";
        s+=vert ? "layout(location=15) flat out uint rncId;\n" : "layout(location=15) flat in uint rncId;\n";
        s+=block;
        if (!vert) s+="layout(set=0,binding=1) uniform sampler2D rncImages[2048];\n"
                      "#define tex0 rncImages[nonuniformEXT(rncData[rncId].rncExtra.x)]\n";
        s+="#define main rwUserMain\n";
        for (int part=1;part<=2;++part) {
            const std::string text=source[part];
            size_t start=0;
            while (start<text.size()) {
                const auto end=text.find('\n',start);
                auto line=text.substr(start,end-start);
                auto pos=line.find_first_not_of(" \t");
                if (pos!=std::string::npos) line.erase(0,pos);
                if (line.find("uniform ")==0) {
                    if (line.find("uniform vec4 ")!=0 && line.find("uniform mat4 ")!=0 &&
                        line.find("uniform sampler2D tex0;")!=0) return false;
                    auto semi=line.find(';');
                    if (semi==std::string::npos || line.find(';',semi+1)!=std::string::npos) return false;
                } else if (line.find("VSIN(ATTRIB_WEIGHTS)")!=0 && line.find("VSIN(ATTRIB_INDICES)")!=0 &&
                           line.find("VSIN(ATTRIB_TEXCOORDS1)")!=0) s+=line+"\n";
                if (end==std::string::npos) break;
                start=end+1;
            }
        }
        s+="#undef main\nvoid main(void) {\n";
        if (vert) s+="rncId=uint(gl_InstanceIndex);\n";
        s+="rwUserMain();\n";
        if (vert) s+="gl_Position.z=(gl_Position.z+gl_Position.w)*0.5;\n";
        s+="}\n";
        return true;
    };
    return make(true,vertex,vs) && make(false,fragment,fs);
}

// Only the standard, unconditional position calculation can consume bounds
// projected with the direct renderer's matrices. Other programs still draw.
static bool rncRigidSource(const char* body,const char* fragment) {
    if (strstr(fragment,"gl_FragDepth") || strstr(body,"//") || strstr(body,"/*") ||
        strstr(body,"#if") || strstr(body,"#undef") || strstr(body,"#include")) return false;
    std::string compact;
    while (*body) {
        if (*body>' ') compact+=*body;
        ++body;
    }
    const std::string prefix="voidmain(void){vec4Vertex=u_world*vec4(in_pos,1.0);gl_Position=u_proj*u_view*Vertex;";
    auto pos=compact.find(prefix);
    if (pos==std::string::npos) return false;
    for (auto name:{"gl_Position","u_world","u_proj","u_view","in_pos","vec4","Vertex","main"})
        if (compact.find(std::string("#define")+name)!=std::string::npos) return false;
    const std::string fog="=DoFog(gl_Position.w);";
    auto read=compact.find(fog,pos+prefix.size());
    if (read!=std::string::npos) compact.erase(read,fog.size());
    return compact.find("gl_Position",pos+prefix.size())==std::string::npos &&
           compact.find("gl_Position")==pos+prefix.find("gl_Position");
}

static void rncCompileBatch(const VkShaderData& sd,const char** vertex,const char** fragment) {
    if (!RncGpuBatchAvailable()) return;
    std::string vs,fs;
    CompiledShader compiled;
    if (!rncProgramSource(sd,vertex,fragment,vs,fs) || !compile(vs,fs,&compiled) ||
        compiled.blockSize || compiled.numTexStages || (compiled.inputMask&~0x27u)) return;
    const RncGpuProgram program={compiled.vs.data(),compiled.fs.data(),
                                compiled.vs.size()*sizeof(uint32),compiled.fs.size()*sizeof(uint32),
                                rncRigidSource(vertex[2],fragment[2]),nullptr,0};
    RncGpuRegisterProgram(sd.vs,&program);
}
