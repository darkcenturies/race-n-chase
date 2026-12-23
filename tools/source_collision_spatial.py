"""Conservative triangle broadphase; native narrowphase and contact order stay intact."""
import re

from tools.source_distances import one

def patch_collision_spatial(name,source):
    if name=='config.h':
        source=one(source,'NUMCOLCACHELINKS = 200,','NUMCOLCACHELINKS = 4096,')
    elif name=='World.cpp':
        source='#include <algorithm>\n#include <cmath>\n'+source
        marker='bool\nCWorld::ProcessLineOfSight(const CVector &point1, const CVector &point2,'
        helper="""namespace {
bool ClipSightLineXY(const CVector& start,const CVector& end,CVector& a,CVector& b){
    if(!std::isfinite(start.x)||!std::isfinite(start.y)||!std::isfinite(start.z)||
       !std::isfinite(end.x)||!std::isfinite(end.y)||!std::isfinite(end.z))return false;
    double enter=0,leave=1;
    const auto clip=[&](double from,double to,double low,double high){
        const double delta=to-from;
        if(delta==0)return from>=low&&from<=high;
        double near=(low-from)/delta,far=(high-from)/delta;
        if(near>far)std::swap(near,far);
        enter=std::max(enter,near);
        leave=std::min(leave,far);
        return enter<=leave;
    };
    constexpr double edge=.01; // Last sector uses a half-open boundary.
    if(!clip(start.x,end.x,WORLD_MIN_X,WORLD_MAX_X-edge)||
       !clip(start.y,end.y,WORLD_MIN_Y,WORLD_MAX_Y-edge))return false;
    const auto at=[&](double t){
        const auto interpolate=[&](double from,double to){return float(from+(to-from)*t);};
        return CVector(std::clamp(interpolate(start.x,end.x),float(WORLD_MIN_X),float(WORLD_MAX_X-edge)),
                       std::clamp(interpolate(start.y,end.y),float(WORLD_MIN_Y),float(WORLD_MAX_Y-edge)),
                       interpolate(start.z,end.z));
    };
    a=at(enter);
    b=at(leave);
    return true;
}
}
"""
        source=one(source,marker,helper+marker)
        # Vertical particle probes bypass ClipSightLineXY. Reject invalid
        # coordinates before converting to an integer or indexing the grid.
        source=one(source,"""\tAdvanceCurrentScanCode();
\tCVector point2(point1.x, point1.y, z2);
\treturn ProcessVerticalLineSector(*GetSector(GetSectorIndexX(point1.x), GetSectorIndexY(point1.y)),""","""    if(!std::isfinite(point1.x) || !std::isfinite(point1.y) ||
       !std::isfinite(point1.z) || !std::isfinite(z2) ||
       point1.x < WORLD_MIN_X || point1.x >= WORLD_MAX_X ||
       point1.y < WORLD_MIN_Y || point1.y >= WORLD_MAX_Y){
        entity = nil;
        return false;
    }
    const int x = GetSectorIndexX(point1.x), y = GetSectorIndexY(point1.y);
    // Rounding near the positive world edge can give the end index.
    if(unsigned(x) >= NUMSECTORS_X || unsigned(y) >= NUMSECTORS_Y){
        entity = nil;
        return false;
    }
    AdvanceCurrentScanCode();
    CVector point2(point1.x, point1.y, z2);
    return ProcessVerticalLineSector(*GetSector(x, y),""")
        for fn,miss in [('ProcessLineOfSight','entity=nil;return false;'),('GetIsLineOfSightClear','return true;')]:
            start=source.index('CWorld::'+fn+'(const CVector &point1,')
            end=source.index('\n#undef LOSARGS',start)
            body=source[start:end]
            body=one(body,'const CVector &point1, const CVector &point2','const CVector &originalStart, const CVector &originalEnd')
            body=one(body,'\tint x, xstart, xend;',f'    CVector point1,point2;\n    if(!ClipSightLineXY(originalStart,originalEnd,point1,point2)){{{miss}}}\n\tint x, xstart, xend;')
            body=one(body,'CColLine(point1, point2)','CColLine(originalStart, originalEnd)')
            # Clamping every boundary crossing also covers round-off at an edge.
            body=re.sub(r'y2 = GetSectorIndexY\(([^;]+)\);',
                        r'y2 = std::clamp(GetSectorIndexY(\1),0,NUMSECTORS_Y-1);',body)
            source=source[:start]+body+source[end:]
    elif name=='ColModel.cpp':
        source='#include "CollisionSpatial.h"\n'+source
        for marker in ('CColModel::RemoveCollisionVolumes(void)\n{','CColModel::RemoveTrianglePlanes(void)\n{',
                       'CColModel::operator=(const CColModel &other)\n{'):
            source=one(source,marker,marker+'\n    Gta2kForgetCollisionIndex(this);')
    elif name=='FileLoader.cpp':
        source='#include "CollisionSpatial.h"\n'+source
        marker='CFileLoader::LoadCollisionModel(uint8 *buf, CColModel &model, char *modelname)\n{'
        source=one(source,marker,marker+'\n    Gta2kForgetCollisionIndex(&model);')
    elif name=='Collision.cpp':
        source='#include "CollisionSpatial.h"\n#include "EnginePerformance.h"\n'+source
        source='''#ifdef GTA2K_SOURCE_TESTING
void SourceCollisionCandidateAudit(bool,const char*);
#endif
'''+source
        source=one(source,'CCollision::Shutdown(void)\n{','CCollision::Shutdown(void)\n{\n    Gta2kClearCollisionIndices();')
        marker='''\tfor(i = 0; i < modelB.numTriangles; i++)
\t\tif(TestSphereTriangle(bsphereAB, modelB.vertices, modelB.triangles[i], modelB.trianglePlanes[i]))'''
        source=one(source,marker,'''    const CVector broadRadius(bsphereAB.radius,bsphereAB.radius,bsphereAB.radius);
    const auto candidates=Gta2kCollisionCandidates(modelB,Gta2kCollisionBox(bsphereAB.center-broadRadius,bsphereAB.center+broadRadius));
#ifdef GTA2K_SOURCE_TESTING
    if(Gta2kCollisionAuditEnabled())for(int audit=0;audit<modelB.numTriangles;++audit)
        if(!candidates.Contains(audit))SourceCollisionCandidateAudit(!TestSphereTriangle(bsphereAB,modelB.vertices,modelB.triangles[audit],modelB.trianglePlanes[audit]),"sphere");
#endif
    for(i=candidates.Next(-1);i<modelB.numTriangles;i=candidates.Next(i))
\t\tif(TestSphereTriangle(bsphereAB, modelB.vertices, modelB.triangles[i], modelB.trianglePlanes[i]))''')
        # Only the scalar PC implementations, not the separate VU pipelines.
        for call,prefix in [('ProcessLineTriangle',''),('ProcessVerticalLineTriangle','\tTempStoredPoly.valid = false;\n')]:
            marker='\tCalculateTrianglePlanes(&model);\n'+prefix+'\tfor(i = 0; i < model.numTriangles; i++){\n\t\tif(ignoreSeeThrough && IsSeeThrough(model.triangles[i].surface)) continue;\n\t\t'+call
            replacement='\tCalculateTrianglePlanes(&model);\n'+prefix+'''    const auto candidates=Gta2kCollisionCandidates(model,Gta2kCollisionBox(newline.p0,newline.p1));
#ifdef GTA2K_SOURCE_TESTING
    if(Gta2kCollisionAuditEnabled())for(int audit=0;audit<model.numTriangles;++audit){
        if(candidates.Contains(audit) || (ignoreSeeThrough && IsSeeThrough(model.triangles[audit].surface)))continue;
        CColPoint auditPoint=point;float auditDistance=coldist;
        SourceCollisionCandidateAudit(!'''+call+'''(newline,model.vertices,model.triangles[audit],model.trianglePlanes[audit],auditPoint,auditDistance'''+(',nullptr' if call=='ProcessVerticalLineTriangle' else '')+'''),"'''+call+'''");
    }
#endif
    for(i=candidates.Next(-1);i<model.numTriangles;i=candidates.Next(i)){
\t\tif(ignoreSeeThrough && IsSeeThrough(model.triangles[i].surface)) continue;
\t\t'''+call
            source=one(source,marker,replacement)
    elif name=='Shadows.cpp':
        source='#include "CollisionSpatial.h"\n'+source
        marker='''\tfloat MinZ = MaxZ - fZDistance;

\tfor ( int32 i = 0; i < pCol->numTriangles; i++ )'''
        source=one(source,marker,'''\tfloat MinZ = MaxZ - fZDistance;

    const gta2k::CollisionBounds query={{MinX,MinY,MinZ},{MaxX,MaxY,MaxZ}};
    const auto candidates=Gta2kCollisionCandidates(*pCol,query);
    for(int32 i=candidates.Next(-1);i<pCol->numTriangles;i=candidates.Next(i))''')
    return source
