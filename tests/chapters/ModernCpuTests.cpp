#include "ModernCpu.h"
#include "ModernCpuMath.h"
#include <bit>
#include <initializer_list>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {
void check(bool ok, int line) {
    if (!ok) {
        std::fprintf(stderr, "ModernCpu check failed on line %d\n", line);
        std::abort();
    }
}
#define CHECK(condition) check((condition), __LINE__)

constexpr int count = 97;
struct Entry {
    bool active;
    uint32_t key;
    const char* name;
};
Entry entries[count]{};
unsigned reads;

int read(int32_t slot, uint32_t* key) {
    ++reads;
    *key = entries[slot].key;
    return entries[slot].active;
}

int match(int32_t slot, const char* name) {
    return std::strcmp(entries[slot].name, name) == 0;
}

int reference(uint32_t key, int low, int high, int cursor, int direction, const char* name) {
    auto accept = [&](int id) {
        return entries[id].active && entries[id].key == key && (!name || match(id, name));
    };
    for (int i = cursor; i >= low && i <= high; i += direction)
        if (accept(i)) return i;
    for (int i = cursor - direction; i >= low && i <= high; i -= direction)
        if (accept(i)) return i;
    return -1;
}

uint32_t randomState = 31211;
uint32_t nextValue() {
    randomState = randomState * 1664525u + 1013904223u;
    return randomState;
}

void resources() {
    RncModelStorage<count> storage{};
    auto* index = storage.get();
    auto query = [&](uint32_t key) {
        return RncModelFind(index, count, read, key, nullptr, nullptr, 0, count - 1, 0, 1);
    };
    CHECK(RncModelNameKey("Mixed", 16) == RncModelNameKey("mIXED", 16));
    const char packed[] = {'a', 'b', 'c'};
    CHECK(RncModelNameKey(packed, 3) == RncModelNameKey("ABC", 3));
    for (int i = 0; i < count; ++i) {
        entries[i] = {i % 3 != 0, static_cast<uint32_t>(i % 7), i & 1 ? "one" : "two"};
    }
    entries[1].key = UINT32_MAX;
    entries[2].key = count; // same bucket as zero
    CHECK(query(0) == RNC_MODEL_SCAN);
    for (int i = 0; i < 32; ++i) query(0);
    CHECK(query(UINT32_MAX) == 1);
    CHECK(query(count) == 2);
    CHECK(query(0) == 7);
    CHECK(query(42) == RNC_MODEL_MISS);
    CHECK(RncModelFind(index, count, read, 0, nullptr, nullptr, 5, 4, 5, 1) == RNC_MODEL_MISS);
    CHECK(RncModelFind(index, count + 1, read, 0, nullptr, nullptr, 0, count, 0, 1) == RNC_MODEL_SCAN);

    // Inserting entries before, within and after a bucket must preserve order.
    for (int id : {0, 3, 96}) {
        entries[id] = {true, 0, "one"};
        RncModelInsert(index, id, 0);
    }
    CHECK(query(0) == 0);
    reads = 0;
    for (int n = 0; n < 30000; ++n) {
        const int low = nextValue() % count;
        const int high = low + nextValue() % (count - low);
        const int cursor = low + nextValue() % (high - low + 1);
        const int direction = n % 2 ? 1 : -1;
        const auto key = nextValue() % 9;
        const char* name = n % 3 ? (n % 5 ? "one" : "two") : nullptr;
        const int actual = RncModelFind(index, count, read, key, name, name ? match : nullptr,
                                        low, high, cursor, direction);
        CHECK(actual == reference(key, low, high, cursor, direction, name));
    }
    // Normal operation should never revisit the full table after warm-up.
#ifdef _MSC_VER
    size_t length = 0;
    CHECK(getenv_s(&length, nullptr, 0, "RESA_MC_VERIFY") == 0);
    if (!length) CHECK(reads == 0);
#else
    if (!std::getenv("RESA_MC_VERIFY")) CHECK(reads == 0);
#endif

    entries[0].active = false;
    entries[1].key = 42;
    storage.changed();
    CHECK(query(0) == RNC_MODEL_SCAN);
    for (int i = 0; i < 32; ++i) query(0);
    CHECK(query(0) == 3);
    CHECK(query(42) == 1);
    CHECK(query(UINT32_MAX) == RNC_MODEL_MISS);
    entries[0] = {true, 42, "two"};
    RncModelInsert(index, 0, 42);
    CHECK(query(42) == 0);
}

struct Vec {
    float x, y, z;
    bool operator==(Vec v) const {
        return std::bit_cast<uint32_t>(x) == std::bit_cast<uint32_t>(v.x) &&
               std::bit_cast<uint32_t>(y) == std::bit_cast<uint32_t>(v.y) &&
               std::bit_cast<uint32_t>(z) == std::bit_cast<uint32_t>(v.z);
    }
};

struct Matrix {
    Vec right;
    unsigned flags;
    Vec forward;
    unsigned type;
    Vec up;
    unsigned padding;
    Vec position;
    unsigned tail;
    Vec& GetRight() { return right; }
    Vec& GetForward() { return forward; }
    Vec& GetUp() { return up; }
    const Vec& GetRight() const { return right; }
    const Vec& GetForward() const { return forward; }
    const Vec& GetUp() const { return up; }
};

Vec transform(const Matrix& m, Vec v) {
    return {m.right.x*v.x + m.forward.x*v.y + m.up.x*v.z,
            m.right.y*v.x + m.forward.y*v.y + m.up.y*v.z,
            m.right.z*v.x + m.forward.z*v.y + m.up.z*v.z};
}

void math() {
    auto scalar = [] { return (static_cast<int>(nextValue() % 100000) - 50000) / 139.f; };
    auto vec = [&] { return Vec{scalar(), scalar(), scalar()}; };
    auto matrix = [&] { return Matrix{vec(), 1, vec(), 2, vec(), 3, vec(), 4}; };
    for (int i = 0; i < 10000; ++i) {
        const Matrix a = matrix(), b = matrix();
        const Vec u = a.right, v = b.forward;
        const Vec cross{u.y*v.z - u.z*v.y, u.z*v.x - u.x*v.z, u.x*v.y - u.y*v.x};
        CHECK(rnc_cpu::cross(u, v) == cross);
        Matrix out = matrix();
        rnc_cpu::compose(out, out.position, a, a.position, b, b.position);
        CHECK(out.right == transform(a, b.right));
        CHECK(out.forward == transform(a, b.forward));
        CHECK(out.up == transform(a, b.up));
        const Vec t = transform(a, b.position);
        const Vec expected{t.x + a.position.x, t.y + a.position.y, t.z + a.position.z};
        CHECK(out.position == expected);
        CHECK(out.flags == 1 && out.type == 2 && out.padding == 3 && out.tail == 4);
    }
}
}

int main() {
    resources();
    math();
}
