#include "Archive.h"

#include <algorithm>
#include <chrono>
#include <iostream>
#include <stdexcept>

namespace {
namespace fs = std::filesystem;
using rnc::stream::Archive;
using Bytes = std::vector<std::uint8_t>;

void check(bool ok, const std::string& message)
{
    if (!ok) throw std::runtime_error(message);
}

struct Scratch {
    fs::path path = fs::temp_directory_path() /
        ("rnc-stream-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    Scratch() { check(fs::create_directory(path), "Cannot create test directory"); }
    ~Scratch() { std::error_code ec; fs::remove_all(path, ec); }
};

void write(const fs::path& path, const std::string& data)
{
    std::ofstream out(path, std::ios::binary);
    out.write(data.data(), static_cast<std::streamsize>(data.size()));
    out.close();
    check(bool(out), "Cannot write fixture");
}

std::string word(std::uint32_t value)
{
    std::string result;
    for (unsigned i = 0; i < 32; i += 8) result.push_back(static_cast<char>((value >> i) & 255));
    return result;
}

std::string row(std::uint32_t offset, std::uint32_t count, std::string name)
{
    name.resize(24, '\0');
    return word(offset) + word(count) + name;
}

void fixtures()
{
    Scratch scratch;
    const auto img = scratch.path / "a.img";
    const auto dir = scratch.path / "a.DIR";
    Archive a;
    Bytes b;
    std::string error;
    auto reject = [&] {
        check(!a.open(img, error) && !error.empty() && a.entries().empty() && !a.recordCount(),
              "Bad image accepted or stale index retained");
    };

    write(img, std::string(2048, 'A') + std::string(2048, 'B'));
    reject();
    const auto first = row(1, 1, std::string("Z.TXD\0junk", 10));
    write(dir, first + row(0, 0, "") + row(0, 1, "a.dff"));
    check(a.open(img, error), error);
    check(a.recordCount() == 3 && a.entries().size() == 2 && a.entries()[0].name == "z.txd", "Index");
    check(a.classicIndex().size() == 3*32 && a.classicIndex()[8] == 'Z' &&
          a.classicIndex()[32+4] == 0 && a.classicIndex()[64+8] == 'a', "Original slot order");
    check(a.read("Z.tXd", b, error) && b == Bytes(2048, 'B'), "Sector lookup");
    check(a.readRange("A.dff", 2046, 2, b, error) && b == Bytes(2, 'A'), "Slice");
    check(!a.readRange("a.dff", 2047, 2, b, error) && b.empty(), "Cross-entry read");
    check(!a.readRange("a.dff", UINT64_MAX, 1, b, error), "Overflowing offset");
    check(!a.readRange("a.dff", 0, SIZE_MAX, b, error), "Overflowing count");
    check(!a.read("absent", b, error) && b.empty(), "Missing entry");

    write(dir, first + row(0, 1, "z.txd"));
    reject();
    write(dir, first + row(0, 2, "other"));
    reject();
    write(dir, first + "x");
    reject();
    write(dir, row(0, 1, "../x"));
    reject();
    write(dir, row(UINT32_MAX, UINT32_MAX, "outside"));
    reject();
    write(dir, row(0, 1, "last.txd"));
    const auto chunk = word(0x16) + word(4) + word(1) + "data";
    write(img, chunk);
    check(a.open(img, error) && a.read("last.txd", b, error) && b.size() == chunk.size(), "Unpadded TXD");
    a = Archive{};
    write(img, chunk.substr(0, chunk.size() - 1));
    reject();

    fs::remove(dir);
    auto embedded = [&](unsigned offset, unsigned count) {
        auto header = "VER2" + word(1) + row(offset, count, "embedded");
        header.resize(2048);
        write(img, header + std::string(2048, 'C'));
    };
    embedded(0, 1);
    reject();
    embedded(1, (2u << 16) | 1);
    reject();
    for (auto size : {1u, (1u << 16) | 3u}) {
        embedded(1, size);
        check(a.open(img, error), error);
        check(a.read("embedded", b, error) && b == Bytes(2048, 'C'), "VER2 sizes");
        a = Archive{};
    }
    write(img, "VER2" + word(UINT32_MAX));
    reject();
}

void inspect(const fs::path& img)
{
    Archive a;
    std::string error;
    check(a.open(img, error), error);
    std::cout << img << " records=" << a.recordCount() << " nonempty=" << a.entries().size();
    for (const auto* e : {&a.entries().front(), &a.entries().back(), a.find("infernus.dff")}) {
        if (!e) continue;
        Bytes all, tail;
        check(a.read(e->name, all, error), error);
        check(all.size() == e->size, "Read size");
        const auto n = (std::min)(all.size(), std::size_t(32));
        check(a.readRange(e->name, all.size() - n, n, tail, error), error);
        check(std::equal(tail.rbegin(), tail.rend(), all.rbegin()), "Mismatched tail");
        std::cout << " " << e->name << "=" << all.size();
    }
    std::cout << "\n";
}
} // namespace

int main(int argc, char** argv)
{
    try {
        fixtures();
        for (int i = 1; i < argc; ++i) inspect(argv[i]);
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
