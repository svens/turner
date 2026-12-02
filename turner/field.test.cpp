#include <turner/test.hpp>
#include <turner/field.hpp>
#include <turner/stun.hpp>
#include <turner/turn.hpp>
#include <turner/value.hpp>
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <concepts>
#include <cstdint>
#include <span>
#include <string_view>
#include <type_traits>
#include <utility>

namespace
{

using namespace std::chrono_literals;
using namespace std::string_view_literals;
using turner::stun;
using turner::turn;
using turner_test::peer_address;

template <auto Attribute>
concept can_require = requires
{
	typename turner::required<Attribute>;
};

template <typename T>
concept testable = requires(const T &value)
{
	value ? 0 : 1;
};

template <typename A, typename B>
concept comparable = requires(const A &a, const B &b)
{
	a == b;
};

using channel = turner::required<turn::channel_number>;
using lifetime = turner::required<turn::lifetime>;
using username = turner::required<stun::username>;
using realm = turner::required<stun::realm>;
using peer = turner::required<turn::xor_peer_address>;
using relayed = turner::required<turn::xor_relayed_address>;
using data = turner::required<turn::data>;
using transport = turner::required<turn::requested_transport>;

static_assert(can_require<turn::channel_number>);
static_assert(can_require<turn::xor_peer_address>);
static_assert(!can_require<turn::dont_fragment>);
static_assert(!can_require<42>);

static_assert(
	std::same_as<
		std::remove_const_t<decltype(channel::attribute)>,
		std::remove_const_t<decltype(turn::channel_number)>
	>
);
static_assert(std::same_as<channel::native_type, uint16_t>);

static_assert(!std::is_default_constructible_v<channel>);
static_assert(std::is_convertible_v<uint16_t, channel>);
static_assert(std::is_convertible_v<int, channel>);
static_assert(std::is_convertible_v<std::chrono::minutes, lifetime>);
static_assert(std::is_convertible_v<const char *, username>);
static_assert(!std::is_convertible_v<std::string_view, channel>);
static_assert(!std::is_convertible_v<std::chrono::milliseconds, lifetime>);
static_assert(!std::is_convertible_v<int, lifetime>);
static_assert(std::is_convertible_v<turner::transport_protocol, transport>);
static_assert(!std::is_convertible_v<int, transport>);
static_assert(std::is_convertible_v<const relayed &, peer>);
static_assert(std::is_convertible_v<const username &, realm>);
static_assert(!std::is_convertible_v<const lifetime &, channel>);
static_assert(std::is_trivially_copyable_v<channel>);
static_assert(std::is_copy_assignable_v<channel>);

static_assert(std::is_convertible_v<const channel &, const uint16_t &>);
static_assert(std::same_as<decltype(*std::declval<const channel &>()), const uint16_t &>);
static_assert(std::same_as<decltype(std::declval<const lifetime &>().operator->()), const std::chrono::seconds *>);
static_assert(!std::is_constructible_v<bool, channel>);
static_assert(!testable<channel>);

static_assert(comparable<channel, int>);
static_assert(comparable<int, channel>);
static_assert(comparable<channel, channel>);
static_assert(comparable<lifetime, lifetime>);
static_assert(comparable<username, username>);
static_assert(comparable<username, const char *>);
static_assert(comparable<lifetime, std::chrono::minutes>);
static_assert(comparable<peer, relayed>);
static_assert(comparable<username, realm>);
static_assert(!comparable<channel, std::string_view>);
static_assert(!comparable<lifetime, username>);
static_assert(!comparable<data, data>);
static_assert(!comparable<data, std::span<const std::byte>>);

static_assert(channel{0x4000} == 0x4000U);
static_assert(0x4000 == channel{0x4000});
static_assert(channel{0x4000} != channel{0x4001});
static_assert(transport{turner::transport_protocol::udp} == turner::transport_protocol::udp);
static_assert(transport{turner::transport_protocol::udp} != turner::transport_protocol::tcp);

struct content
{
	turner::required<turn::xor_peer_address> xor_peer_address;
	turner::required<turn::lifetime> lifetime;
};

template <typename Lifetime>
concept designated_without_peer = requires(Lifetime value)
{
	content{.lifetime = value};
};

template <typename Lifetime>
concept designated_with_peer = requires(Lifetime value)
{
	content{.xor_peer_address = peer_address, .lifetime = value};
};

template <typename Lifetime>
concept designated_with_empty_peer = requires(Lifetime value)
{
	content{.xor_peer_address = {}, .lifetime = value};
};

static_assert(designated_with_peer<std::chrono::seconds>);
static_assert(!designated_without_peer<std::chrono::seconds>);
static_assert(!designated_with_empty_peer<std::chrono::seconds>);

TEST_CASE("field")
{
	SECTION("required")
	{
		const content value{.xor_peer_address = peer_address, .lifetime = 10min};
		CHECK(*value.xor_peer_address == peer_address);
		CHECK(value.xor_peer_address == peer_address);
		CHECK(value.xor_peer_address->port == peer_address.port);
		CHECK(value.lifetime == 600s);
		CHECK(600s == value.lifetime);
		CHECK(value.lifetime != 60s);

		const std::chrono::seconds &native = value.lifetime;
		CHECK(native == 600s);

		username name = "user";
		CHECK(name == "user"sv);
		name = "other";
		CHECK(*name == "other"sv);

		CHECK(value.lifetime == value.lifetime);
		CHECK(value.lifetime != lifetime{60s});

		const relayed address{{peer_address.address, peer_address.port}};
		const content copy{.xor_peer_address = address, .lifetime = value.lifetime};
		CHECK(copy.xor_peer_address == address);
		CHECK(address == value.xor_peer_address);

		const realm other = name;
		CHECK(other == name);
	}
}

} // namespace
