"""Exercise the actual generated indexed texture path without a graphics device."""

from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

from tests.engine import staged


class MenuTextureTest(unittest.TestCase):
    @unittest.skipUnless(shutil.which("cl"), "Requires Visual C++")
    def test_pixel_channels_alpha_stride_and_fallback(self):
        loader = staged()["engine/vendor/librw/src/d3d/d3d8.cpp"]
        begin = loader.index("if (pallen == 256 && numLevels == 1")
        indexed = loader[begin:loader.index("if(ras){", begin)]
        fixture = r"""
#include <cassert>
#include <cstring>
#include <cstdint>
using uint8 = uint8_t;
using uint32 = uint32_t;
#define nil nullptr
struct Raster {
    enum { TEXTURE=4, C8888=0x500, MIPMAP=0x8000, AUTOMIPMAP=0x1000,
           LOCKWRITE=1, LOCKNOFETCH=2 };
    int stride = 68;
    uint8 pixels[68*16]{};
    static Raster *create(int w, int h, int depth, int format) {
        assert(w==16 && h==16 && depth==32 && format==(TEXTURE|C8888));
        return new Raster;
    }
    uint8 *lock(int, int) { return pixels; }
    void unlock(int) {}
    void destroy() { delete this; }
};
struct Image { void destroy() {} };
void rwFree(void*) {}
void conv_BGRA8888_from_RGBA8888(uint8 *out, uint8 *in) {
    out[0]=in[2]; out[1]=in[1]; out[2]=in[0]; out[3]=in[3];
}
Raster *decode(uint8 *data, uint8 *palette, int numLevels, uint32 size) {
    Raster *ras = nil;
    Image image, *img=&image;
    int width=16, height=16, format=Raster::TEXTURE, pallen=256;
""" + indexed + r"""
    return nil;
}
int main() {
    uint8 pixels[256], palette[1024];
    for (int i=0; i<256; ++i) {
        pixels[i]=255-i;
        palette[4*i]=i; palette[4*i+1]=i^0x55;
        palette[4*i+2]=255-i; palette[4*i+3]=i;
    }
    auto r=decode(pixels,palette,1,256);
    assert(r);
    for (int i=0; i<256; ++i) {
        uint8 expected[4];
        conv_BGRA8888_from_RGBA8888(expected, palette+4*pixels[i]);
        assert(!memcmp(expected,r->pixels+(i/16)*68+(i%16)*4,4));
        assert(r->pixels[(i/16)*68+64]==0);
    }
    r->destroy();
    assert(!decode(pixels,palette,2,256));
    assert(!decode(pixels,palette,1,255));
    memset(pixels,255,sizeof pixels);
    assert(!decode(pixels,palette,1,256));
}
"""
        with tempfile.TemporaryDirectory() as work:
            folder = Path(work)
            (folder / "test.cpp").write_text(fixture, encoding="ascii")
            subprocess.run(["cl", "/nologo", "/EHsc", "/std:c++17", "test.cpp"], cwd=folder, check=True)
            subprocess.run([folder / "test.exe"], cwd=folder, check=True)
