"""Use native Windows memory headroom for the renderer-independent streaming cache."""

from tools.source_distances import one


SECTOR_EVICTION = (
    'DeleteRwObjectsBehindCameraInSectorList',
    'DeleteRwObjectsNotInFrustumInSectorList',
)


def patch_streaming_declarations(source):
    source = one(source, '#include "Game.h"', '#include "Game.h"\n\nclass CEntity;')
    request = 'static void RequestModel(int32 model, int32 flags);'
    source = one(source, request, request+'\n\tstatic void RequestVisibleModel(CEntity& entity);')
    evict = 'static void DeleteRwObjectsBehindCamera(size_t mem); // originally signed'
    source = one(source, evict, evict+'\n\tstatic void EvictWorldObjects(size_t mem, bool keepNearbyRoads);')
    for name in SECTOR_EVICTION:
        declaration = f'{name}(CPtrList &list, size_t mem)'
        source = one(source, declaration, f'{name}(CPtrList &list, size_t mem, bool keepNearbyRoads)')
    return source


def patch_visibility_requests(source):
    start = source.index('\nCRenderer::ScanSectorList(')
    end = source.index('\nCRenderer::ScanSectorList_Subway(', start)
    body = source[start:end]
    old = 'CStreaming::RequestModel(ent->GetModelIndex(), 0);'
    if body.count(old) != 4:
        raise ValueError('Pinned renderer visibility requests differ')
    return source[:start]+body.replace(old, 'CStreaming::RequestVisibleModel(*ent);')+source[end:]


def patch_road_residency(source):
    source = one(source, '#include "Entity.h"', '#include "Entity.h"\n#include "Building.h"')
    source = one(source, '#define STREAM_DIST 80.0f', '''#define STREAM_DIST 80.0f

namespace {
bool IsRoadWithinCameraRange(CEntity& entity, float distance)
{
    if (!entity.IsBuilding() || !static_cast<CBuilding&>(entity).GetIsATreadable())
        return false;
    const auto* collision = CModelInfo::GetColModel(entity.GetModelIndex());
    const auto center = collision ? entity.GetMatrix() * collision->boundingSphere.center : entity.GetPosition();
    const auto delta = center - TheCamera.GetPosition();
    return gta2k::streaming::WithinRoadWorkingSet(delta.x, delta.y,
        collision ? collision->boundingSphere.radius : 0.f, distance);
}
}

void CStreaming::RequestVisibleModel(CEntity& entity)
{
    const auto id = entity.GetModelIndex();
    const auto state = ms_aInfoForModel[id].m_loadState;
    if ((state == STREAMSTATE_NOTLOADED || state == STREAMSTATE_INQUEUE) &&
        IsRoadWithinCameraRange(entity, STREAM_DIST)) {
        // The end-of-update queue purge can otherwise drop a road before a
        // channel opens. A queued mesh also needs its queued texture promoted.
        if (state == STREAMSTATE_INQUEUE) {
            const auto txd = CModelInfo::GetModelInfo(id)->GetTxdSlot();
            if (!HasTxdLoaded(txd)) RequestTxd(txd, STREAMFLAGS_PRIORITY);
        }
        RequestModel(id, STREAMFLAGS_PRIORITY);
        return;
    }
    RequestModel(id, 0);
}''')
    start = source.index('CStreaming::DeleteRwObjectsBehindCamera(size_t mem)')
    end = source.index('CStreaming::DeleteRwObjectsInSectorList(', start)
    sweep = source[start:end]
    sweep = one(sweep, 'CStreaming::DeleteRwObjectsBehindCamera(size_t mem)\n{', '''CStreaming::DeleteRwObjectsBehindCamera(size_t mem)
{
    EvictWorldObjects(mem, true);
    if (ms_memoryUsed && ms_memoryUsed >= mem)
        EvictWorldObjects(mem, false);
}

void
CStreaming::EvictWorldObjects(size_t mem, bool keepNearbyRoads)
{''')
    for index, axis in (('ix', 'X'), ('iy', 'Y')):
        coordinate = axis.lower()
        sector = f'CWorld::GetSectorIndex{axis}(TheCamera.GetPosition().{coordinate})'
        sweep = one(sweep, sector, f'Min(Max({sector}, 0), NUMSECTORS_{axis} - 1)')
        for old, new in (
            (f'Max({index} + 10, 0)', f'Min({index} + 10, NUMSECTORS_{axis} - 1)'),
            (f'Min({index} - 10, NUMSECTORS_{axis} - 1)', f'Max({index} - 10, 0)'),
        ):
            sweep = one(sweep, old, new)
    for name in SECTOR_EVICTION:
        for entity_list in ('BUILDINGS', 'DUMMIES', 'OBJECTS'):
            call = f'{name}(sect->m_lists[ENTITYLIST_{entity_list}], mem)'
            if call not in sweep:
                raise ValueError(f'Pinned sector eviction call is missing: {call}')
            sweep = sweep.replace(call, call[:-1]+', keepNearbyRoads)')
    source = source[:start]+sweep+source[end:]
    for name in SECTOR_EVICTION:
        site = f'{name}(CPtrList &list, size_t mem)'
        start = source.index(site)
        end = source.index('\n}\n', start)
        body = one(source[start:end], site, f'{name}(CPtrList &list, size_t mem, bool keepNearbyRoads)')
        body = one(body, 'm_next){\n\t\t\te->DeleteRwObject();', '''m_next){
            // A camera turn should not discard nearby road or bridge geometry.
            if (keepNearbyRoads && IsRoadWithinCameraRange(*e, 2.f * STREAM_DIST))
                continue;
\t\t\te->DeleteRwObject();''')
        source = source[:start]+body+source[end:]
    return source


def patch_streaming_memory(source):
    source = '''#ifdef _WIN32
#define WITHWINDOWS
#endif
#include "StreamingMemory.h"
#include <cstdio>
'''+source
    declaration = 'size_t CStreaming::ms_memoryAvailable;'
    source = one(source, declaration, declaration+'''
#ifdef GTA_PC
namespace {
size_t streamingPeak = 0;
size_t streamingPressureEvents = 0;
#ifdef _WIN32
ULONGLONG nextStreamingBudgetRetry = 0;
MEMORYSTATUSEX streamingMemorySample{};
#endif

size_t AvailableStreamingBudget(size_t legacyAvailable)
{
#ifdef _WIN32
    MEMORYSTATUSEX memory{};
    memory.dwLength = sizeof(memory);
    if(GlobalMemoryStatusEx(&memory)) {
        streamingMemorySample = memory;
        return gta2k::streaming::Budget(memory.ullTotalPhys, memory.ullAvailPhys,
                                       memory.ullAvailPageFile, CStreaming::ms_memoryUsed);
    }
    if (!legacyAvailable && CStreaming::ms_memoryAvailable) return CStreaming::ms_memoryAvailable;
#endif
    return gta2k::streaming::LegacyBudget(legacyAvailable);
}

#ifdef _WIN32
size_t RefreshStreamingBudget(size_t budget)
{
    const auto now = GetTickCount64();
    if (now < nextStreamingBudgetRetry) return budget;
    nextStreamingBudgetRetry = now + 1000;
    return AvailableStreamingBudget(0);
}
#endif

void ReportStreamingBudget(size_t budget)
{
#ifdef _WIN32
    if(!streamingPeak && !streamingPressureEvents)
        return;
    char path[256];
    const int length = std::snprintf(path, sizeof(path), "%sgta-2k.log", CFileMgr::GetRootDirName());
    if(length < 0 || size_t(length) >= sizeof(path))
        return;
    if(auto* log = std::fopen(path, "a")){
        std::fprintf(log, "Streaming cache: peak %zu MiB of %zu MiB, %zu pressure events (archive bytes)\\n",
            streamingPeak / gta2k::streaming::MiB,
            budget / gta2k::streaming::MiB, streamingPressureEvents);
        if (streamingMemorySample.dwLength)
            std::fprintf(log, "Last streaming budget sample: available RAM %llu MiB, available commit %llu MiB, vehicle model target %d of %d\\n",
                streamingMemorySample.ullAvailPhys / gta2k::streaming::MiB,
                streamingMemorySample.ullAvailPageFile / gta2k::streaming::MiB,
                gta2k::streaming::VehicleModelTarget(budget, MAXVEHICLESLOADED), int(MAXVEHICLESLOADED));
        std::fclose(log);
    }
#endif
}
}
#endif
''')
    source = one(source, '''	ms_memoryAvailable = (_dwMemAvailPhys - 10*MB)/2;
	if(ms_memoryAvailable < 50*MB)
		ms_memoryAvailable = 50*MB;
	desiredNumVehiclesLoaded = (int32)((ms_memoryAvailable / MB - 50) / 3 + 12);''', '''	streamingPeak = streamingPressureEvents = 0;
#ifdef _WIN32
	nextStreamingBudgetRetry = 0;
	streamingMemorySample = {};
#endif
	ms_memoryAvailable = AvailableStreamingBudget(_dwMemAvailPhys);
	desiredNumVehiclesLoaded = gta2k::streaming::VehicleModelTarget(ms_memoryAvailable, MAXVEHICLESLOADED);''')
    source = one(source, 'CStreaming::Update(void)\n{', '''CStreaming::Update(void)
{
#if defined(GTA_PC) && defined(_WIN32)
    // Sampling changes future load decisions. Eviction stays on the load path.
    ms_memoryAvailable = RefreshStreamingBudget(ms_memoryAvailable);
    desiredNumVehiclesLoaded = gta2k::streaming::VehicleModelTarget(ms_memoryAvailable, MAXVEHICLESLOADED);
#endif''')
    source = one(source, 'CStreaming::Shutdown(void)\n{', '''CStreaming::Shutdown(void)
{
#ifdef GTA_PC
    ReportStreamingBudget(ms_memoryAvailable);
#endif''')
    charged = 'ms_memoryUsed += ms_aInfoForModel[streamId].GetCdSize() * CDSTREAM_SECTOR_SIZE;'
    if source.count(charged) != 2:
        raise ValueError('Pinned streaming accounting sites differ')
    source = source.replace(charged, charged+'''
#ifdef GTA_PC
    streamingPeak = (std::max)(streamingPeak, ms_memoryUsed);
#endif''')
    start = source.index('CStreaming::RemoveReferencedTxds(size_t mem)')
    end = source.index('CStreaming::RemoveUnusedModelsInLoadedList', start)
    eviction = one(source[start:end],
        'for(si = ms_endLoadedList.m_prev; si != &ms_startLoadedList; si = si->m_prev){',
        '''for(si = ms_endLoadedList.m_prev; si != &ms_startLoadedList; ){
        // RemoveModel detaches the current entry and clears its links.
        auto* previous = si->m_prev;''')
    eviction = one(eviction, '\t}\n\treturn false;', '\t\tsi = previous;\n\t}\n\treturn false;')
    eviction = one(eviction, 'CTxdStore::GetNumRefs(streamId-STREAM_OFFSET_TXD) == 0){',
        '''CTxdStore::GetNumRefs(streamId-STREAM_OFFSET_TXD) == 0 &&
           !IsTxdUsedByRequestedModels(streamId-STREAM_OFFSET_TXD)){''')
    source = source[:start] + eviction + source[end:]
    source = one(source,
        '\t\t\tMakeSpaceFor(size * CDSTREAM_SECTOR_SIZE);\n'
        '\t\t\tConvertBufferToObject(ms_pStreamingBuffer[0], streamId);',
        '''            // The synchronous request has left the queue before eviction.
            const int txd = streamId < STREAM_OFFSET_TXD
                ? CModelInfo::GetModelInfo(streamId)->GetTxdSlot() : -1;
            if (txd >= 0) CTxdStore::AddRef(txd);
            MakeSpaceFor(size * CDSTREAM_SECTOR_SIZE);
            if (txd >= 0) CTxdStore::RemoveRefWithoutDelete(txd);
            ConvertBufferToObject(ms_pStreamingBuffer[0], streamId);''')
    at = source.index('CStreaming::MakeSpaceFor(int32 size)')
    old = '''#define MB (1024 * 1024)
	if(ms_memoryAvailable == 0) {
		extern size_t _dwMemAvailPhys;
		ms_memoryAvailable = (_dwMemAvailPhys - 10 * MB) / 2;
		if(ms_memoryAvailable < 50 * MB) ms_memoryAvailable = 50 * MB;
	}
#undef MB'''
    new = '''#ifdef GTA_PC
	if(ms_memoryAvailable == 0) {
		extern size_t _dwMemAvailPhys;
		ms_memoryAvailable = AvailableStreamingBudget(_dwMemAvailPhys);
	}
#endif'''
    tail = one(source[at:], old, new)
    tail = one(tail, '''	while(ms_memoryUsed >= ms_memoryAvailable - size)
		if(!RemoveLeastUsedModel()) {
			DeleteRwObjectsBehindCamera(ms_memoryAvailable - size);''', '''	const size_t request = size > 0 ? size_t(size) : 0;
	size_t target = gta2k::streaming::SpaceBeforeLoad(ms_memoryAvailable, request);
#if defined(GTA_PC) && defined(_WIN32)
	if (ms_memoryUsed > target) {
		ms_memoryAvailable = RefreshStreamingBudget(ms_memoryAvailable);
		target = gta2k::streaming::SpaceBeforeLoad(ms_memoryAvailable, request);
	}
#endif
#ifdef GTA_PC
	if (ms_memoryUsed > target)
		++streamingPressureEvents;
#endif
	while (ms_memoryUsed > target)
		if(!RemoveLeastUsedModel()) {
			// The eviction sweep stops strictly below its threshold.
			DeleteRwObjectsBehindCamera(target + 1);''')
    return patch_road_residency(source[:at]+tail)
