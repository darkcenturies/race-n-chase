"""Exercise the actual generated smoke branches with no game or renderer."""
import os
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory
import unittest

from tests.engine import staged


@unittest.skipUnless(os.name == "nt", "Windows PC game")
class SmokeRegistrationTest(unittest.TestCase):
    def test_outlet_lifetime_is_independent_of_native_particle_cap(self):
        vswhere = Path(os.environ["ProgramFiles(x86)"]) / "Microsoft Visual Studio/Installer/vswhere.exe"
        if not vswhere.is_file():
            self.skipTest("Visual Studio discovery unavailable")
        flags = subprocess.CREATE_NO_WINDOW
        setup = subprocess.check_output([vswhere, "-latest", "-products", "*", "-requires",
            "Microsoft.VisualStudio.Component.VC.Tools.x86.x64", "-find", r"VC\Auxiliary\Build\vcvars64.bat"],
            text=True, creationflags=flags).strip()
        if not setup:
            self.skipTest("C++ tools unavailable")
        with TemporaryDirectory() as temp:
            engine = Path(temp)
            # Keep the actual outlet guards, replacing only the exhaust hardware and position setup.
            src = staged()["vehicles/Automobile.cpp"]
            start = src.index("if(bEngineOn && (fwdSpeed < 90.0f")
            gate = src[start:src.index("CVector exhaustPos", start)]
            begin = src.index("n = 4.0f*m_fGasPedal;", start)
            exhaust = src[begin:src.index("\n\t\t}", begin)]
            begin = src.index("if(engineStatus >= ENGINE_STATUS_ON_FIRE && m_fHealth <= 250.f)", start)
            smoke = src[begin:src.index("damagePos = outlet.smoke;", begin)]
            car = engine / "Automobile.cpp"
            car.write_text(PROBE.replace("EXHAUST_BRANCH", gate + exhaust + "\n}")
                           .replace("SMOKE_BRANCH", smoke))
            cmd = f'call "{setup}" >nul && cl /nologo /EHsc /std:c++17 "{car}" /Fo"{engine / "probe.obj"}" /Fe"{engine / "probe.exe"}"'
            subprocess.run(cmd, shell=True, check=True, creationflags=flags)
            subprocess.run([engine / "probe.exe"], check=True, timeout=15, creationflags=flags)


PROBE = r"""
#include <cassert>
struct Distance {float x; float MagnitudeSqr() const {return x*x;}};
Distance operator-(Distance d,float x){return {d.x-x};}
struct {float GetPosition(){return 0;}} TheCamera;
enum {ENGINE_STATUS_ON_FIRE=10, PARTICLE_EXHAUST_FUMES=1};
struct CParticle {static inline int count=0;static int* AddParticle(int,int,int){++count;return &count;}};
struct Car {
    int pipes=0, engines=0, engineStatus=7, damagePos=0;
    float m_fHealth=550, distance=4, m_fGasPedal=1;
    bool pixel=true,bEngineOn=true,dblExhaust=true;
    Distance GetPosition(){return {distance};}
    bool Re3PixelUsesSurface(){return pixel;}
    int Re3PixelEngineOutlet(Car*,int,bool){return ++engines;}
    void Re3PixelExhaust(int*,int,Car&){++pipes;}
    void emit(float fwdSpeed){
        int pos1=1,pos2=2,dir=0,n,i;
        EXHAUST_BRANCH
        SMOKE_BRANCH
    }
};
int main(){
    Car car;
    car.emit(89);
    assert(car.engines==1 && car.pipes==10 && CParticle::count==10);
    for(int tick=0;tick<30;++tick)car.emit(90+tick);
    assert(car.engines==31 && car.pipes==70 && CParticle::count==10);
    car.dblExhaust=false;car.m_fGasPedal=-1;
    car.emit(-20);
    assert(car.engines==32 && car.pipes==71 && CParticle::count==10);
    car.distance=100;car.emit(120);
    assert(car.engines==32 && car.pipes==71);
    car.distance=4;car.pixel=false;car.emit(120);
    assert(car.engines==32 && car.pipes==71);
    car.pixel=true;car.engineStatus=ENGINE_STATUS_ON_FIRE;car.m_fHealth=200;
    car.bEngineOn=false;car.emit(120);
    assert(car.engines==32 && car.pipes==71 && CParticle::count==10);
}
"""
