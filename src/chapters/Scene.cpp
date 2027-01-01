#include "Scene.h"
#include "Campaign.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>

namespace rnc::chapters {
namespace {
constexpr std::size_t limit = 4000000;
void validate(bool ok) {
    if (!ok) throw std::runtime_error("Invalid world instance data");
}
}

// Windows x64 little-endian binary IPL. The 12 counters are 16-bit,
// followed by 12 file-relative offsets. Each instance occupies 40 bytes.
void Scene::appendBinary(std::span<const std::uint8_t> bytes) {
    validate(bytes.size() >= 76 && std::memcmp(bytes.data(),"bnry",4) == 0);
    const auto count = bytes[4] + (std::size_t(bytes[5]) << 8);
    if (!count) return;
    std::uint32_t start;
    std::memcpy(&start, bytes.data()+28, 4);
    validate(count <= 32767 && start >= 76 && start <= bytes.size() &&
             count <= (bytes.size()-start)/40 && objects.size() <= limit-count);
    auto old = objects.size();
    for (std::size_t i=0; i<count; ++i) {
        const auto* row = bytes.data()+start+40*i;
        Placement item{};
        std::memcpy(item.position.data(),row,12);
        std::memcpy(&item.model,row+28,4);
        std::memcpy(item.rotation.data(),row+12,16);
        item.hasRotation = true;
        for (auto v : item.rotation) {
            if (!std::isfinite(v)) {
                objects.resize(old);
                throw std::runtime_error("Nonfinite binary IPL rotation");
            }
        }
        for (auto v : item.position) {
            if (!std::isfinite(v)) {
                objects.resize(old);
                throw std::runtime_error("Nonfinite binary IPL position");
            }
        }
        objects.push_back(item);
    }
}

Scene Scene::read(const Campaign& campaign) {
    Scene scene;
    const auto& mount = campaign.source;
    std::string error;
    if (!mount.chapter.manifest.empty()) {
        scene.objects = readPlacements(mount,mount.chapter.manifest);
        validate(scene.objects.size() <= limit);
        std::vector<std::uint8_t> block;
        for (const auto& entry : campaign.archive.entries()) {
            if (!entry.name.ends_with(".ipl")) continue;
            if (!campaign.archive.read(entry.name,block,error)) throw std::runtime_error(error);
            scene.appendBinary(block);
        }
    }
    std::vector<stories::Instance> items;
    for (const auto& world : campaign.volumes) {
        for (std::size_t i=0; i<world.sectors().size(); ++i) {
            if (!world.instances(i, items, error)) throw std::runtime_error(error);
            validate(items.size() <= limit-scene.objects.size());
            // The packed transforms are local to staggered sector origins.
            // Keep Z as stored until the chapter resolves the active interior.
            const auto& cell = world.sectors()[i];
            const auto& grid = mount.chapter.grid;
            for (const auto& instance : items) {
                auto point = instance.translation;
                point[0] += grid.x(cell.x, cell.y);
                point[1] += grid.y(cell.y);
                scene.objects.push_back({instance.resource, point});
            }
            ++scene.sectors;
        }
    }
    validate(!scene.objects.empty());
    return scene;
}

// Diagnostic top-down density view. Trim coordinate outliers for the
// view only. Keep the same horizontal and vertical units within each map.
std::string Scene::density() const {
    constexpr int side = 256;
    std::string grid(side*side,'0');
    if (objects.empty()) return grid;
    double mid[2]{}, width = 1.;
    std::vector<float> coord;
    coord.reserve(objects.size());
    for (int axis=0; axis<2; ++axis) {
        coord.clear();
        for (const auto& item : objects) coord.push_back(item.position[axis]);
        std::sort(coord.begin(),coord.end());
        auto tail = coord.size()/1000;
        double lo = coord[tail], hi = coord[coord.size()-1-tail];
        mid[axis] = (lo+hi)*0.5;
        width = std::max(width,hi-lo);
    }
    for (const auto& item : objects) {
        auto x = (item.position[0]-mid[0])*(side-8)/width + side*0.5;
        auto y = (mid[1]-item.position[1])*(side-8)/width + side*0.5;
        if (x>=0 && x<side && y>=0 && y<side) {
            auto& cell=grid[int(y)*side+int(x)];
            if (cell<'9') ++cell;
        }
    }
    return grid;
}
}
