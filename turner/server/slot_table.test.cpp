#include <turner/server/slot_table.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <tuple>

namespace
{

struct tag;
using id = turner::server::basic_id<tag>;
using table = turner::server::slot_table<tag, int, 3>;

id acquire (table &slots)
{
	const auto acquired = slots.acquire();
	REQUIRE(acquired.has_value());
	return *acquired;
}

TEST_CASE("slot_table")
{
	table slots;

	SECTION("dense indices")
	{
		CHECK(acquire(slots).index() == 0);
		CHECK(acquire(slots).index() == 1);
		CHECK(acquire(slots).index() == 2);
	}

	SECTION("first acquire")
	{
		const auto a = acquire(slots);
		CHECK(a == id{{.index = 0, .generation = 1}});
		CHECK(a != id{});
	}

	SECTION("value")
	{
		const auto a = acquire(slots);
		const auto b = acquire(slots);
		slots[a] = 1;
		slots[b] = 2;
		CHECK(slots[a] == 1);
		CHECK(slots[b] == 2);
	}

	SECTION("reuse after release")
	{
		const auto a = acquire(slots);
		const auto b = acquire(slots);
		slots.release(a);
		const auto c = acquire(slots);
		CHECK(c == id{{.index = a.index(), .generation = 2}});
		CHECK(c != a);
		CHECK(acquire(slots).index() == 2);
		CHECK(b.index() == 1);
	}

	SECTION("free list order")
	{
		const auto a = acquire(slots);
		const auto b = acquire(slots);
		slots.release(a);
		slots.release(b);
		CHECK(acquire(slots).index() == b.index());
		CHECK(acquire(slots).index() == a.index());
	}

	SECTION("generation wrap skips 0")
	{
		auto a = acquire(slots);
		for (auto i = 1U; i < UINT16_MAX; ++i)
		{
			slots.release(a);
			a = *slots.acquire();
		}
		CHECK(a == id{{.index = 0, .generation = UINT16_MAX}});
		slots.release(a);
		a = acquire(slots);
		CHECK(a == id{{.index = 0, .generation = 1}});
		CHECK(a != id{});
	}

	SECTION("full")
	{
		std::ignore = acquire(slots);
		std::ignore = acquire(slots);
		std::ignore = acquire(slots);
		CHECK_FALSE(slots.acquire().has_value());
	}

	SECTION("full then release")
	{
		const auto a = acquire(slots);
		std::ignore = acquire(slots);
		std::ignore = acquire(slots);
		slots.release(a);
		CHECK(acquire(slots).index() == a.index());
		CHECK_FALSE(slots.acquire().has_value());
	}
}

} // namespace
