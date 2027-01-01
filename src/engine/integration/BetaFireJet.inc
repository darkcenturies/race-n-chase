#include "VehicleRules.h"
// Use the original cannon points, gravity, lifetime and collision. Only the
// ribbon changes. Fade both edges into the scene around a pale cyan core.
static void RenderBetaJet(const CVector &a, const CVector &b, const CVector &offset, int alpha)
{
    const auto& jet=VehicleRules::Cannon();
    for (int side = -1; side <= 1; side += 2) {
        const CVector outer = offset * (side * jet.width);
        const CVector points[] = { a, a + outer, b, b + outer };
        for (int j = 0; j < 4; ++j) {
            RwIm3DVertex *v = &WaterCannonVertices[j];
            RwIm3DVertexSetPos(v, points[j].x, points[j].y, points[j].z);
            if (j & 1)
                RwIm3DVertexSetRGBA(v, jet.edge[0], jet.edge[1], jet.edge[2], 0);
            else
                RwIm3DVertexSetRGBA(v, jet.core[0], jet.core[1], jet.core[2], alpha);
        }
        if (RwIm3DTransform(WaterCannonVertices, WATERCANNONVERTS, NULL, rwIM3D_VERTEXUV)) {
            RwIm3DRenderIndexedPrimitive(rwPRIMTYPETRILIST, WaterCannonIndexList, WATERCANNONINDEXES);
            RwIm3DEnd();
        }
    }
}
