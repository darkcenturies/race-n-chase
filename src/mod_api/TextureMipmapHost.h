#pragma once
namespace rw { struct Texture; }
// Complete native dictionary textures before they enter any renderer cache.
void Re3CompleteTextureMips(rw::Texture*);
#ifdef RW_D3D11
bool Re3ConvertSingleLevelD3D11Texture(rw::Texture*);
bool Re3QueueSingleLevelD3D11Texture(rw::Texture*);

class Re3StreamedTextureBatch {
    struct Work;
    Work* work = nullptr;
    friend bool Re3QueueSingleLevelD3D11Texture(rw::Texture*);
public:
    class CaptureScope {
        Re3StreamedTextureBatch* previous;
    public:
        explicit CaptureScope(Re3StreamedTextureBatch&);
        ~CaptureScope();
        CaptureScope(const CaptureScope&) = delete;
        CaptureScope& operator=(const CaptureScope&) = delete;
    };
    Re3StreamedTextureBatch();
    ~Re3StreamedTextureBatch();
    Re3StreamedTextureBatch(const Re3StreamedTextureBatch&) = delete;
    Re3StreamedTextureBatch& operator=(const Re3StreamedTextureBatch&) = delete;
    bool Ready() const;
    bool Finish();
};
#endif
struct Re3TextureMipStats {unsigned complete,generated,failed,workerFiltered,workerCreated;};
Re3TextureMipStats Re3TextureMipStatistics();
