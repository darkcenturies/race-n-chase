#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <rw.h>
#include "Explore.h"
#ifdef RNC_STORY_RUNTIME
#include "core/Display.h"
#endif
#include "ScriptStart.h"
#include "Campaign.h"
#include "Models.h"
#include "Walk.h"
#include "Scene.h"
#include <algorithm>
#include <chrono>
#include <optional>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <stdexcept>
#include <unordered_set>

namespace rnc::chapters {
namespace {
constexpr float rad = 3.14159265f/180.f;
struct Input {
    bool quit{}, held[256]{};
    int mouseX{}, mouseY{};
};
LRESULT CALLBACK events(HWND w, UINT msg, WPARAM key, LPARAM arg) {
    auto state = reinterpret_cast<Input*>(GetWindowLongPtrW(w,GWLP_USERDATA));
    if (!state) return DefWindowProcW(w,msg,key,arg);
    switch (msg) {
    case WM_CLOSE: state->quit = true; return 0;
    case WM_KEYDOWN: case WM_KEYUP:
        if (key < 256) state->held[key] = msg == WM_KEYDOWN;
        if (key == VK_ESCAPE) state->quit = true;
        return 0;
    case WM_KILLFOCUS:
        std::fill_n(state->held,256,false);
        break;
    case WM_INPUT: {
        RAWINPUT data{};
        UINT size = sizeof(data);
        if (GetRawInputData(reinterpret_cast<HRAWINPUT>(arg), RID_INPUT, &data, &size,
                            sizeof(RAWINPUTHEADER)) == sizeof(data) && data.header.dwType == RIM_TYPEMOUSE &&
                !(data.data.mouse.usFlags & MOUSE_MOVE_ABSOLUTE)) {
            state->mouseX += data.data.mouse.lLastX;
            state->mouseY += data.data.mouse.lLastY;
        }
        break;
    }
    }
    return DefWindowProcW(w,msg,key,arg);
}

HWND window(Input& input,const Chapter& chapter,const std::wstring& controls) {
    WNDCLASSW cls{};
    cls.hInstance = GetModuleHandleW(nullptr);
    cls.lpfnWndProc = events;
    cls.lpszClassName = L"RncChapterView";
    cls.hCursor = LoadCursorW(nullptr,MAKEINTRESOURCEW(32512));
    if (!RegisterClassW(&cls)) throw std::runtime_error("Cannot register game window");
    auto style = WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX;
    RECT rect{0,0,LONG(chapter.explore.width),LONG(chapter.explore.height)};
    AdjustWindowRect(&rect,style,FALSE);
    auto title = chapter.label + L"   |   " + controls;
    auto handle = CreateWindowW(cls.lpszClassName,title.c_str(),style,CW_USEDEFAULT,CW_USEDEFAULT,
                   rect.right-rect.left,rect.bottom-rect.top,nullptr,nullptr,cls.hInstance,nullptr);
    if (!handle) throw std::runtime_error("Cannot create chapter window");
    SetWindowLongPtrW(handle,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(&input));
    RAWINPUTDEVICE mouse{1,2,0,handle};
    RegisterRawInputDevices(&mouse,1,sizeof(mouse));
#ifdef RNC_STORY_RUNTIME
    RncDisplayAttach(handle,0);
#endif
    ShowWindow(handle,SW_SHOW);
    return handle;
}

void geometry(rw::Clump* c, Walk& ground) {
    FORLIST(link,c->atomics) {
        auto a=rw::Atomic::fromClump(link);
        auto g=a->geometry;
        if (!g || !g->triangles || g->numVertices<=0 || !g->numMorphTargets ||
            !g->morphTargets[0].vertices || !a->getFrame()) continue;
        std::vector<rw::V3d> vertices(g->numVertices);
        rw::V3d::transformPoints(vertices.data(),g->morphTargets[0].vertices,g->numVertices,a->getFrame()->getLTM());
        auto point=[&](unsigned i){auto v=vertices[i]; return Point{v.x,v.y,v.z};};
        for (int i=0;i<g->numTriangles;++i) {
            auto* ix=g->triangles[i].v;
            if (ix[0]<vertices.size() && ix[1]<vertices.size() && ix[2]<vertices.size())
                ground.triangle(point(ix[0]),point(ix[1]),point(ix[2]));
        }
    }
}

struct District {
    const Campaign& campaign;
    Models models;
    Scene scene;
    stream::Archive extra;
    Walk ground;
    Point center{};
    std::unordered_map<std::string,rw::TexDictionary*> textures;
    std::unordered_map<unsigned,rw::Clump*> meshes;
    std::unordered_map<size_t,rw::Clump*> instances;

    explicit District(const Campaign& c,const Chapter::Explore& cfg)
        : campaign(c),models(readModels(c)),scene(Scene::read(c)),
          ground(cfg.bodyRadius,cfg.bodyHeight,cfg.stepHeight,cfg.slope,cfg.spawnRange) {
        const auto secondary="models/gta_int.img";
        if (std::filesystem::exists(c.source.data/secondary)) {
            std::string err;
            if (!extra.open(c.source.asset(secondary),err)) throw std::runtime_error(err);
        }
    }
    ~District(){
        for (auto& [_,c]:instances) c->destroy();
        for (auto& [_,c]:meshes) if(c) c->destroy();
        for (auto& [_,d]:textures) if(d) d->destroy();
    }

    bool read(const std::string& name, std::vector<uint8_t>& bytes) {
        std::string error;
        if (campaign.archive.find(name)) return campaign.archive.read(name,bytes,error);
        if (extra.find(name)) return extra.read(name,bytes,error);
        // Only bare, ordinary archive names can be loose model files.
        if (name.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_.-")!=std::string::npos) return false;
        auto path=std::filesystem::path("models")/name;
        if (!std::filesystem::exists(campaign.source.data/path)) return false;
        std::ifstream in(campaign.source.asset(path),std::ios::binary|std::ios::ate);
        auto length=in.tellg();
        if (length<=0 || length>128*1024*1024) return false;
        bytes.resize(size_t(length));
        return bool(in.seekg(0).read(reinterpret_cast<char*>(bytes.data()),length));
    }

    rw::TexDictionary* dictionary(const std::string& name) {
        auto [it,added]=textures.emplace(name,nullptr);
        if (!added) return it->second;
        std::vector<uint8_t> bytes;
        if (!read(name+".txd",bytes)) return nullptr;
        rw::StreamMemory s;
        s.open(bytes.data(),static_cast<rw::uint32>(bytes.size()));
        if (!rw::findChunk(&s,rw::ID_TEXDICTIONARY,nullptr,nullptr)) return nullptr;
        auto dict=rw::TexDictionary::streamRead(&s);
        if (dict) {
            FORLIST(link,dict->textures) {
                auto tex=rw::Texture::fromDict(link);
                if (tex->raster) tex->raster=rw::Raster::convertTexToCurrentPlatform(tex->raster);
            }
        }
        return it->second=dict;
    }

    rw::Clump* load(const Placement& placement,const Model& model) {
        auto [it,added]=meshes.emplace(placement.model,nullptr);
        if (added) {
            std::vector<uint8_t> bytes;
            if (!read(model.name+".dff",bytes)) return nullptr;
            rw::StreamMemory s;
            s.open(bytes.data(),static_cast<rw::uint32>(bytes.size()));
            if (!rw::findChunk(&s,rw::ID_CLUMP,nullptr,nullptr)) return nullptr;
            auto old=rw::TexDictionary::getCurrent();
            auto txd=dictionary(model.txd);
            rw::TexDictionary::setCurrent(txd ? txd : old);
            it->second=rw::Clump::streamRead(&s);
            rw::TexDictionary::setCurrent(old);
        }
        if (!it->second) return nullptr;
        auto c=it->second->clone();
        if (!c) return nullptr;
        auto f=c->getFrame();
        auto& p=placement.position;
        auto& r=placement.rotation;
        auto& scale=placement.scale;
        rw::V3d pos{p[0],p[1],p[2]}, size{scale[0],scale[1],scale[2]};
        f->scale(&size,rw::COMBINEREPLACE);
        if (r[0]*r[0]+r[1]*r[1]+r[2]*r[2]+r[3]*r[3]>.0001f) {
            auto q=rw::normalize(rw::makeQuat(r[3],-r[0],-r[1],-r[2]));
            f->rotate(&q,rw::COMBINEPOSTCONCAT);
        }
        f->translate(&pos,rw::COMBINEPOSTCONCAT);
        return c;
    }

    void update(Point feet) {
        center=feet;
        const auto& policy=campaign.source.chapter.explore;
        std::unordered_set<unsigned> used;
        std::unordered_set<std::string> dictionaries;
        ground.clear();
        for (size_t i=0;i<scene.objects.size();++i) {
            const auto& item=scene.objects[i];
            float dx=item.position[0]-feet.x, dy=item.position[1]-feet.y;
            float distance=std::hypot(dx,dy);
            auto it=models.find(item.model);
            auto obj=instances.find(i);
            if (distance>policy.radius || it==models.end() || !it->second.active(policy.hour) ||
                it->second.name.starts_with("lod") || distance>std::max(policy.nearby,it->second.distance+policy.margin)) {
                if (obj!=instances.end()) {
                    obj->second->destroy();
                    instances.erase(obj);
                }
                continue;
            }
            used.insert(item.model);
            dictionaries.insert(it->second.txd);
            if (obj==instances.end()) {
                auto c=load(item,it->second);
                if (!c) continue;
                obj=instances.emplace(i,c).first;
            }
            geometry(obj->second,ground);
        }
        std::erase_if(meshes,[&](auto& pair) {
            if (used.contains(pair.first)) return false;
            if (pair.second) pair.second->destroy();
            return true;
        });
        std::erase_if(textures,[&](auto& pair) {
            if (dictionaries.contains(pair.first)) return false;
            if (pair.second) pair.second->destroy();
            return true;
        });
        std::printf("district %.2f %.2f %.2f objects=%zu models=%zu dictionaries=%zu\n",
            feet.x,feet.y,feet.z,instances.size(),meshes.size(),textures.size());
        std::fflush(stdout);
    }
};
}

int explore(const Campaign& campaign, const std::wstring& controls) {
    std::optional<Point> spawn;
    try {
        const auto start=decodeScriptStart(campaign.scripts.main(),campaign.source.chapter.format);
        for (const auto& instruction:start.instructions) {
            if (instruction.command!=StartCommand::CreatePlayer) continue;
            const auto& args=instruction.args;
            spawn=Point{std::get<float>(args.at(1)),std::get<float>(args.at(2)),std::get<float>(args.at(3))};
            break;
        }
        std::printf("startup decoded=%u stop=%04x spawn=%d\n",start.handled,start.opcode,int(spawn.has_value()));
    } catch (const std::runtime_error& error) {
        // A modified script may start differently. The data-defined walk
        // location remains usable without the optional script shortcut.
        std::fprintf(stderr,"Script start unavailable: %s\n",error.what());
    }
    Input input;
    auto cfg=campaign.source.chapter.explore;
    auto hwnd=window(input,campaign.source.chapter,controls);
#ifdef RNC_STORY_RUNTIME
    RECT client{};
    if (RncDisplayDesktop() && GetClientRect(hwnd,&client) && client.right>0 && client.bottom>0) {
        cfg.width=client.right;
        cfg.height=client.bottom;
    }
#endif
    if (!rw::Engine::init()) throw std::runtime_error("Renderer initialization failed");
    rw::registerMeshPlugin();
    rw::registerNativeDataPlugin();
    rw::registerAtomicRightsPlugin();
    rw::registerMaterialRightsPlugin();
    rw::registerSkinPlugin();
    rw::registerHAnimPlugin();
    rw::registerMatFXPlugin();
    rw::registerUVAnimPlugin();
    auto native=reinterpret_cast<SDL_Window*>(hwnd);
    rw::EngineOpenParams params{};
    params.window=&native;
    params.width=cfg.width;
    params.height=cfg.height;
    params.windowtitle="reGTA";
    if (!rw::Engine::open(&params) || !rw::Engine::start())
        throw std::runtime_error("Could not start Vulkan");
    rw::Texture::setLoadTextures(false);
    unsigned slot=0;
    for (unsigned i=0;i<campaign.sky.slots;i++)
        if (campaign.sky.hours[i]<=cfg.hour) slot=i;
    const auto& weather=campaign.sky.timecycle[slot][0];
    auto world=rw::World::create();
    auto light=rw::Light::create(rw::Light::AMBIENT);
    light->setColor(cfg.ambient,cfg.ambient,cfg.ambient);
    world->addLight(light);
    auto cam=rw::Camera::create();
    auto frame=rw::Frame::create();
    cam->setFrame(frame);
    cam->frameBuffer=rw::Raster::create(cfg.width,cfg.height,0,rw::Raster::CAMERA);
    cam->zBuffer=rw::Raster::create(cfg.width,cfg.height,0,rw::Raster::ZBUFFER);
    world->addCamera(cam);
    rw::V2d view{1.f,float(cfg.height)/cfg.width};
    cam->setNearPlane(.1f);
    cam->setFarPlane(cfg.radius);
    cam->fogPlane=cfg.radius*cfg.fog;
    cam->setViewWindow(&view);
    const auto& color=weather.skyBottom;
    rw::RGBA sky{color[0],color[1],color[2],255};
    {
        District district(campaign,cfg);
        Point feet{};
        float yaw{}, pitch{};
        auto reset=[&](Point destination) {
            const auto before=feet;
            feet=destination;
            yaw=cfg.yaw*rad;
            pitch=0;
            district.update(feet);
            if (!district.ground.place(feet)) {
                if (destination.x==cfg.x && destination.y==cfg.y)
                    throw std::runtime_error("No walkable surface near this start");
                feet=before;
                district.update(feet);
                return;
            }
            std::printf("start %.2f %.2f %.2f\n",feet.x,feet.y,feet.z);
            std::fflush(stdout);
        };
        const Point origin{cfg.x,cfg.y,cfg.z};
        reset(origin);
        auto last=std::chrono::steady_clock::now();
        while (!input.quit) {
            MSG msg;
            while (PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)) {
                if (msg.message==WM_QUIT) input.quit=true;
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
            }
            if (input.quit) break;
            if (IsIconic(hwnd)) { WaitMessage(); continue; }
            auto now=std::chrono::steady_clock::now();
            float dt=std::min(.06f,std::chrono::duration<float>(now-last).count());
            last=now;
            auto& key=input.held;
            if (key['R']) { key['R']=false; reset(origin); }
            if (key[VK_HOME] && spawn) { key[VK_HOME]=false; reset(*spawn); }
            yaw+=(key[VK_RIGHT]-key[VK_LEFT])*cfg.turn*rad*dt + input.mouseX*rad*cfg.turn/cfg.width;
            pitch+=(key[VK_UP]-key[VK_DOWN])*cfg.turn*rad*dt - input.mouseY*rad*cfg.turn/cfg.width;
            input.mouseX=input.mouseY=0;
            pitch=std::clamp(pitch,-1.5f,1.5f);
            float fwd=float(key['W']-key['S']), right=float(key['D']-key['A']);
            float speed=(key[VK_SHIFT]?cfg.sprint:cfg.speed)/std::max(1.f,std::hypot(fwd,right));
            float x=std::sin(yaw),y=std::cos(yaw);
            if (fwd || right) district.ground.move(feet,speed*(x*fwd+y*right),speed*(y*fwd-x*right),dt);
            if (std::hypot(feet.x-district.center.x,feet.y-district.center.y)>cfg.refresh)
                district.update(feet);
            frame->matrix.lookAt({x*std::cos(pitch),y*std::cos(pitch),std::sin(pitch)},{0,0,1});
            frame->matrix.pos={feet.x,feet.y,feet.z+cfg.eye};
            frame->updateObjects();
            cam->clear(&sky,rw::Camera::CLEARIMAGE|rw::Camera::CLEARZ);
            cam->beginUpdate();
            rw::SetRenderState(rw::ZTESTENABLE,0);
            rw::SetRenderState(rw::ZWRITEENABLE,0);
            rw::SetRenderState(rw::FOGENABLE,0);
            rw::SetRenderState(rw::CULLMODE,rw::CULLNONE);
            rw::SetRenderStatePtr(rw::TEXTURERASTER,nullptr);
            rw::RWDEVICE::Im2DVertex background[4]{};
            for (int i=0;i<4;i++) {
                auto& v=background[i];
                auto& rgb=i<2 ? weather.skyTop : weather.skyBottom;
                v.setScreenX(i%2 ? float(cfg.width) : 0.f);
                v.setScreenY(i<2 ? 0.f : float(cfg.height));
                v.setScreenZ(rw::im2d::GetNearZ());
                v.setRecipCameraZ(1.f);
                v.setColor(rgb[0],rgb[1],rgb[2],255);
            }
            rw::im2d::RenderPrimitive(rw::PRIMTYPETRISTRIP,background,4);
            rw::SetRenderState(rw::ZTESTENABLE,1);
            rw::SetRenderState(rw::ZWRITEENABLE,1);
            rw::SetRenderState(rw::CULLMODE,rw::CULLNONE);
            rw::SetRenderState(rw::FOGCOLOR,0xff000000u|(color[0]<<16)|(color[1]<<8)|color[2]);
            rw::SetRenderState(rw::FOGENABLE,1);
            rw::SetRenderState(rw::ALPHATESTFUNC,rw::ALPHAGREATEREQUAL);
            rw::SetRenderState(rw::ALPHATESTREF,85);
            for (auto& [id,c]:district.instances) {
                FORLIST(link,c->atomics) {
                    auto a=rw::Atomic::fromClump(link);
                    if (cam->frustumTestSphere(a->getWorldBoundingSphere())!=rw::Camera::SPHEREOUTSIDE)
                        a->render();
                }
            }
            cam->endUpdate();
            cam->showRaster(0);
        }
        std::printf("finish %.2f %.2f %.2f yaw %.2f\n",feet.x,feet.y,feet.z,yaw);
        std::fflush(stdout);
    }
    world->removeLight(light);
    light->destroy();
    world->removeCamera(cam);
    cam->frameBuffer->destroy();
    cam->zBuffer->destroy();
    cam->frameBuffer=cam->zBuffer=nullptr;
    cam->setFrame(nullptr);
    frame->destroy();
    cam->destroy();
    world->destroy();
    rw::Engine::stop();
    rw::Engine::close();
    rw::Engine::term();
    DestroyWindow(hwnd);
    return 0;
}
}
