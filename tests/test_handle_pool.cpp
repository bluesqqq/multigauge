#include <doctest/doctest.h>

#include <multigauge/container/GenerationalHandle.h>
#include <multigauge/container/HandlePool.h>

namespace {

using Handle = mg::GenerationalHandle<struct PoolTag, std::uint8_t, 2>;
using Pool = mg::HandlePool<int, Handle>;

} // namespace

TEST_CASE("handle pool maintains swap removal, reuse and clear invariants") {
    Pool pool;
    const auto first = pool.emplace(10);
    const auto middle = pool.emplace(20);
    const auto last = pool.emplace(30);
    const auto tail = pool.emplace(40);
    REQUIRE(pool.size() == 4);
    CHECK_FALSE(pool.emplace(50).valid());

    REQUIRE(pool.remove(middle));
    REQUIRE(pool.get(tail));
    CHECK(*pool.get(tail) == 40);
    REQUIRE(pool.remove(first));
    REQUIRE(pool.get(last));
    CHECK(*pool.get(last) == 30);
    REQUIRE(pool.remove(tail));
    CHECK_FALSE(pool.remove(middle));
    CHECK(pool.get({}) == nullptr);

    const auto reused = pool.emplace(50);
    CHECK(reused.slot() == tail.slot());
    CHECK(reused != tail);
    CHECK(pool.size() == 2);
    int sum = 0;
    for (int value : pool) sum += value;
    CHECK(sum == 80);

    pool.clear();
    pool.clear();
    CHECK(pool.empty());
    const auto next = pool.emplace(60);
    REQUIRE(next.valid());
    CHECK(*pool.get(next) == 60);
    for (const auto old : {first, middle, last, tail, reused}) {
        CHECK_FALSE(pool.exists(old));
        CHECK(pool.get(old) == nullptr);
    }
}

TEST_CASE("handle pool retires slots when their encoded generation is exhausted") {
    Pool pool(63);
    for (int i = 0; i < 4; ++i) {
        const auto handle = pool.emplace(i);
        REQUIRE(handle.valid());
        CHECK(handle.slot() == static_cast<unsigned>(i));
        CHECK(handle.generation() == 63);
        if (i % 2 == 0) {
            REQUIRE(pool.remove(handle));
        } else {
            pool.clear();
        }
        CHECK_FALSE(pool.exists(handle));
    }
    CHECK_FALSE(pool.emplace(42).valid());
    CHECK(pool.empty());

    Pool invalidGeneration(64);
    CHECK_FALSE(invalidGeneration.emplace(1).valid());
    CHECK(invalidGeneration.empty());
}
