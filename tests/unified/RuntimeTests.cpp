#include "Selector.h"
#include "Runtime.h"
#include "timing/Clock.h"
#include <iostream>
#include <chrono>
#include <fstream>
#include <limits>
#include <stdexcept>
namespace fs = std::filesystem;
using namespace rnc::unified;

void check(bool good) {
    if (!good) throw std::runtime_error("Unexpected configuration or clock result");
}
template<typename F>
void reject(F f) {
    try { f(); } catch (const std::runtime_error&) { return; }
    throw std::runtime_error("Invalid input accepted");
}
int main() try {
    struct Scratch {
        fs::path file;
        ~Scratch() { std::error_code ec; fs::remove(file, ec); }
    } scratch{fs::temp_directory_path() / ("rnc-config-" +
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".txt")};
    const auto& file = scratch.file;
    check(!fs::exists(file));
    auto selector = [&](std::string key, std::string label) {
        std::ofstream out(file);
        out << R"({"window":"W","heading":"H","hint":"I","stock":"S","missing":"M",)"
            << R"("ready":"R","unavailable":"U","games":[{"id":2,"key":")" << key
            << R"(","label":")" << label << R"(","folders":["demo/data"]}]})";
        out.close();
        return readSelector(file);
    };
    check(selector("test", "First").titles.at(0).label == L"First");
    check(selector("test", "Changed").titles.at(0).label == L"Changed");
    reject([&] { selector("../invalid", "Changed"); });
    auto render = [&](const char* body) {
        std::ofstream(file) << "[vulkan]\n" << body;
        return readRenderSettings(file);
    };
    check(!readRenderSettings({}).binds);
    check(render("grade=1,0.5,-0.01\nglow=0.1,1\nreuse_binds=1\n").binds);
    reject([&] { render("grade=1,2,NaN"); });
    reject([&] { render("glow=3,1"); });
    reject([&] { render("reuse_binds=1\nreuse_binds=0"); });
    rnc::timing::Clock clock;
    for (unsigned fps : {30u, 60u, 120u, 144u, 2000u}) {
        clock = {};
        unsigned steps = 0;
        double fraction = 0;
        for (unsigned i = 0; i < fps; ++i) {
            const auto update = clock.advance(1.0 / fps, 30, 2);
            steps += update.count;
            fraction = update.fraction;
        }
        check(std::abs(steps + fraction - 30) < 1e-8);
        check(clock.advance(15, 30, 2).count == 2);
        check(clock.advance(0, 30, 2).fraction == 0);
        check(clock.advance(std::numeric_limits<double>::infinity(), 30, 2).count == 0);
    }
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
