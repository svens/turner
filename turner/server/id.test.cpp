#include <turner/server/id.hpp>
#include <catch2/catch_template_test_macros.hpp>
#include <catch2/catch_test_macros.hpp>
#include <concepts>
#include <cstdint>
#include <type_traits>

namespace
{

using turner::server::allocation_id;
using turner::server::client_channel_id;
using turner::server::peer_channel_id;

TEMPLATE_TEST_CASE("id", "", client_channel_id, peer_channel_id, allocation_id)
{
	SECTION("default")
	{
		constexpr TestType id;
		STATIC_CHECK(id.index() == 0);
		STATIC_CHECK(id == TestType{});
	}

	SECTION("layout")
	{
		STATIC_CHECK(sizeof(TestType) == 2 * sizeof(uint16_t));
		STATIC_CHECK(std::is_trivially_copyable_v<TestType>);
	}

	SECTION("fields")
	{
		constexpr TestType id{{.index = 1, .generation = 2}};
		STATIC_CHECK(id.index() == 1);
		STATIC_CHECK(id != TestType{});
		STATIC_CHECK(id == TestType{{.index = 1, .generation = 2}});
		STATIC_CHECK(id != TestType{{.index = 1, .generation = 3}});
		STATIC_CHECK_FALSE(std::is_convertible_v<typename TestType::fields, TestType>);
	}
}

TEST_CASE("id/kinds")
{
	SECTION("not comparable or convertible across kinds")
	{
		STATIC_CHECK_FALSE(std::equality_comparable_with<client_channel_id, peer_channel_id>);
		STATIC_CHECK_FALSE(std::equality_comparable_with<client_channel_id, allocation_id>);
		STATIC_CHECK_FALSE(std::equality_comparable_with<peer_channel_id, allocation_id>);
		STATIC_CHECK_FALSE(std::is_convertible_v<client_channel_id, peer_channel_id>);
		STATIC_CHECK_FALSE(std::is_convertible_v<client_channel_id, allocation_id>);
		STATIC_CHECK_FALSE(std::is_convertible_v<peer_channel_id, allocation_id>);
	}
}

} // namespace
