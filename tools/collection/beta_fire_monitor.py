"""Bind the E3 Fire Truck's own wheel geometry and articulating nozzle."""
from pathlib import Path
REACH = 1.08  # E3 Fire Truck nozzle geometry in the 1.0 pack


def patch(engine):
    def edit(file, key, replacement, count=1):
        path = engine / "src" / file
        raw = path.read_bytes()
        eol = b"\r\n" if b"\r\n" in raw else b"\n"
        old, new = (v.encode().replace(b"\n", eol) for v in (key, replacement))
        if raw.count(old) != count:
            raise ValueError(f"Expected {count} occurrences of {key!r} in {path}")
        path.write_bytes(raw.replace(old, new))

    model = "modelinfo/VehicleModelInfo.cpp"
    wheels = "if(desc[i].flags & VEHICLE_FLAG_ADD_WHEEL){"
    edit(model, wheels, wheels + """
            if (CollectionFeatures::BetaFireTruck() && !CGeneral::faststricmp(GetModelName(), "firetruk")) {
                RpAtomic *wheel = (RpAtomic*)GetFirstObject(assoc.frame);
                if (wheel) {
                    CVisibilityPlugins::SetAtomicRenderCallback(wheel, CVisibilityPlugins::RenderVehicleHiDetailCB);
                    continue;
                }
            }""")

    car = "vehicles/Automobile.cpp"
    # The housing owns yaw. Pitch stays local to the child barrel. Keep
    # independent legacy barrels working and update even on trigger release.
    edit(car, '#include "RwHelper.h"', '#include "RwHelper.h"\n#include "NodeName.h"')
    initial = """if (m_aCarNodes[CAR_BUMP_REAR]) {
\t\tCMatrix mat(RwFrameGetMatrix(m_aCarNodes[CAR_BUMP_REAR]));
\t\tCVector pos = mat.GetPosition();
\t\tmat.SetRotate(Clamp(m_fCarGunUD, DEGTORAD(-5.0f), DEGTORAD(15.0f)), 0.0f, -m_fCarGunLR);
\t\tmat.Translate(pos);
\t\tmat.UpdateRW();
\t}"""
    edit(car, initial, """auto aimMonitor = [this](float pitch) {
        RwFrame *gun = m_aCarNodes[CAR_BUMP_REAR];
        RwFrame *parent = RwFrameGetParent(gun);
        CMatrix nozzle(RwFrameGetMatrix(gun));
        CVector pos = nozzle.GetPosition();
        float yaw = -m_fCarGunLR;
        if (parent && CollectionFeatures::BetaFireTruck() &&
            !CGeneral::faststricmp(GetFrameNodeName(parent), "cistern_hi")) {
            CMatrix tank(RwFrameGetMatrix(parent));
            pos = tank.GetPosition();
            tank.SetRotateZOnly(yaw);
            tank.UpdateRW();
            nozzle.SetRotateX(pitch);
        } else {
            nozzle.SetRotate(pitch, 0.0f, yaw);
            nozzle.Translate(pos);
        }
        nozzle.UpdateRW();
        return pos;
    };
    if (m_aCarNodes[CAR_BUMP_REAR])
        aimMonitor(Clamp(m_fCarGunUD, DEGTORAD(-5.0f), DEGTORAD(15.0f)));""")
    pivot = """CVector localOffset(0.0f, 0.75f, 0.0f);
\t\tCVector localPos(0.0f, 1.05f, 2.02f);"""
    edit(car, pivot, pivot + """
        if (CollectionFeatures::BetaFireTruck() && m_aCarNodes[CAR_BUMP_REAR]) {
            localPos = aimMonitor(m_fCarGunUD);
            localOffset.y = """ + str(REACH) + """f;
        }""", 2)

    water = "renderer/WaterCannon.cpp"
    (engine / "src/renderer/BetaFireJet.inc").write_bytes(Path(__file__).with_name("BetaFireJet.inc").read_bytes())
    signature = "void CWaterCannon::Render(void)"
    edit(water, signature, '#include "CollectionFeatures.h"\n#include "PixelHost.h"\n#include "ParticleType.h"\n#include "BetaFireJet.inc"\n\n' + signature)
    edit(water, signature + "\n{", signature + "\n{\n#ifdef RW_D3D9\n    if (Re3PixelParticleKind(PARTICLE_WATER_CANNON)==5) return;\n#endif")
    raster = "RwRenderStateSet(rwRENDERSTATETEXTURERASTER,     (void *)gpWaterRaster);"
    edit(water, raster, """const bool e3Jet = CollectionFeatures::BetaFireTruck();
    RwRenderStateSet(rwRENDERSTATETEXTURERASTER, e3Jet ? NULL : (void *)gpWaterRaster);""")
    draw = "if ( RwIm3DTransform(WaterCannonVertices, WATERCANNONVERTS, NULL, rwIM3D_VERTEXUV) )"
    edit(water, draw, """if (e3Jet)
                RenderBetaJet(m_avecPos[pointA], m_avecPos[pointB], offset, color);
            else """ + draw)
    end = "RwRenderStateSet(rwRENDERSTATEZWRITEENABLE,      (void *)TRUE);"
    edit(water, end, """if (e3Jet)
        RwRenderStateSet(rwRENDERSTATETEXTURERASTER, (void *)gpWaterRaster);
    """ + end)
