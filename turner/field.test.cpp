#include <turner/test.hpp>
#include <turner/field.hpp>
#include <turner/msturn.hpp>
#include <turner/stun.hpp>
#include <turner/turn.hpp>
#include <turner/value.hpp>
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace
{

using namespace std::chrono_literals;
using namespace std::string_view_literals;
using turner::stun;
using turner::turn;
using turner_test::peer_address;
using turner_test::server_address;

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

template <typename A, typename B>
concept orderable = requires(const A &a, const B &b)
{
	a < b;
};

using channel = turner::required<turn::channel_number>;
using lifetime = turner::required<turn::lifetime>;
using username = turner::required<stun::username>;
using realm = turner::required<stun::realm>;
using peer = turner::required<turn::xor_peer_address>;
using relayed = turner::required<turn::xor_relayed_address>;
using data = turner::required<turn::data>;
using transport = turner::required<turn::requested_transport>;
using bandwidth = turner::required<turner::msturn::bandwidth>;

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
static_assert(!std::is_convertible_v<const bandwidth &, channel>);
static_assert(!std::is_convertible_v<const channel &, bandwidth>);

struct to_int
{
	operator int () const noexcept;
};

static_assert(!std::is_convertible_v<to_int, channel>);
static_assert(std::is_trivially_copyable_v<channel>);
static_assert(std::is_trivially_copyable_v<peer>);
static_assert(sizeof(channel) == sizeof(channel::native_type));
static_assert(sizeof(peer) == sizeof(peer::native_type));
static_assert(!std::is_default_constructible_v<peer>);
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
static_assert(transport{turner::transport_protocol::udp} == transport{turner::transport_protocol::udp});
static_assert(channel{0x4000} == bandwidth{0x4000U});
static_assert(bandwidth{0x4000U} == channel{0x4000});
static_assert(channel{1} == std::optional<int>{1});
static_assert(std::optional<int>{1} == channel{1});

static_assert(orderable<lifetime, std::chrono::minutes>);
static_assert(orderable<std::chrono::minutes, lifetime>);
static_assert(orderable<lifetime, lifetime>);
static_assert(orderable<channel, channel>);
static_assert(orderable<channel, int>);
static_assert(orderable<channel, bandwidth>);
static_assert(orderable<username, std::string_view>);
static_assert(!orderable<lifetime, username>);
static_assert(!orderable<data, data>);

static_assert(lifetime{60s} < 2min);
static_assert(2min > lifetime{60s});
static_assert(lifetime{60s} <= lifetime{60s});
static_assert((lifetime{60s} <=> 1min) == 0);
static_assert(channel{1} < channel{2});
static_assert(channel{1} < bandwidth{2U});
static_assert(bandwidth{1U} < channel{2});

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

template <auto Attribute>
concept can_optional = requires
{
	typename turner::optional<Attribute>;
};

template <typename Field, typename Fallback>
concept has_value_or = requires(const Field &field, Fallback &&fallback)
{
	field.value_or(std::forward<Fallback>(fallback));
};

template <typename Field, typename Fallback>
concept has_rvalue_value_or = requires(Field &&field, Fallback &&fallback)
{
	std::move(field).value_or(std::forward<Fallback>(fallback));
};

using optional_channel = turner::optional<turn::channel_number>;
using optional_lifetime = turner::optional<turn::lifetime>;
using optional_username = turner::optional<stun::username>;
using optional_peer = turner::optional<turn::xor_peer_address>;
using optional_relayed = turner::optional<turn::xor_relayed_address>;
using optional_data = turner::optional<turn::data>;
using optional_bandwidth = turner::optional<turner::msturn::bandwidth>;

static_assert(can_optional<turn::channel_number>);
static_assert(!can_optional<turn::dont_fragment>);
static_assert(!can_optional<42>);
static_assert(std::same_as<optional_channel::native_type, uint16_t>);
static_assert(std::derived_from<optional_channel, std::optional<uint16_t>>);

template <typename Field>
concept has_value = requires(const Field &field)
{
	field.value();
};

template <typename Field>
concept has_rvalue_value = requires(Field &&field)
{
	std::move(field).value();
};

static_assert(!has_value<optional_channel>);
static_assert(!has_rvalue_value<optional_channel>);

static_assert(std::is_nothrow_default_constructible_v<optional_channel>);
static_assert(std::is_convertible_v<uint16_t, optional_channel>);
static_assert(std::is_convertible_v<int, optional_channel>);
static_assert(std::is_convertible_v<std::chrono::minutes, optional_lifetime>);
static_assert(std::is_convertible_v<const char *, optional_username>);
static_assert(std::is_convertible_v<turner::transport_protocol, turner::optional<turn::requested_transport>>);
static_assert(std::is_convertible_v<const relayed &, optional_peer>);
static_assert(std::is_convertible_v<const optional_relayed &, optional_peer>);
static_assert(std::is_convertible_v<const std::optional<uint16_t> &, optional_channel>);
static_assert(std::is_convertible_v<const std::optional<std::chrono::minutes> &, optional_lifetime>);
static_assert(std::is_convertible_v<const std::optional<int> &, optional_channel>);
static_assert(!std::is_convertible_v<const optional_lifetime &, optional_channel>);
static_assert(!std::is_convertible_v<std::string_view, optional_channel>);
static_assert(std::is_convertible_v<std::nullopt_t, optional_lifetime>);
static_assert(!std::is_convertible_v<const optional_lifetime &, lifetime>);
static_assert(std::is_convertible_v<const channel &, optional_channel>);
static_assert(std::is_convertible_v<const bandwidth &, optional_channel>);
static_assert(std::is_convertible_v<const optional_bandwidth &, optional_channel>);
static_assert(std::is_assignable_v<optional_lifetime &, std::nullopt_t>);
static_assert(std::is_assignable_v<optional_lifetime &, std::optional<std::chrono::hours>>);
static_assert(!std::is_constructible_v<channel, optional_channel>);
static_assert(std::is_trivially_copyable_v<optional_channel>);
static_assert(std::is_copy_assignable_v<optional_channel>);

static_assert(std::same_as<decltype(*std::declval<const optional_channel &>()), const uint16_t &>);
static_assert(
	std::same_as<decltype(std::declval<const optional_lifetime &>().operator->()), const std::chrono::seconds *>
);
static_assert(testable<optional_channel>);
static_assert(!std::is_convertible_v<optional_channel, bool>);
static_assert(!std::is_convertible_v<const optional_channel &, const uint16_t &>);

static_assert(has_value_or<optional_lifetime, std::chrono::minutes>);
static_assert(has_value_or<optional_username, const char *>);
static_assert(has_value_or<optional_username, std::string &>);
static_assert(has_value_or<optional_username, std::string_view>);
static_assert(!has_value_or<optional_username, std::string>);
static_assert(!has_value_or<optional_data, std::vector<std::byte>>);
static_assert(has_rvalue_value_or<optional_username, std::string_view>);
static_assert(!has_rvalue_value_or<optional_username, std::string>);
static_assert(!has_rvalue_value_or<optional_data, std::vector<std::byte>>);

static_assert(comparable<optional_channel, int>);
static_assert(comparable<int, optional_channel>);
static_assert(comparable<optional_channel, optional_channel>);
static_assert(comparable<optional_channel, std::optional<uint16_t>>);
static_assert(comparable<std::optional<uint16_t>, optional_channel>);
static_assert(comparable<optional_lifetime, lifetime>);
static_assert(comparable<lifetime, optional_lifetime>);
static_assert(comparable<optional_peer, optional_relayed>);
static_assert(comparable<optional_peer, relayed>);
static_assert(comparable<relayed, optional_peer>);
static_assert(optional_channel{} == std::nullopt);
static_assert(std::nullopt != optional_channel{0x4000});
static_assert(!comparable<optional_channel, std::optional<std::string>>);
static_assert(!comparable<std::optional<std::string>, optional_channel>);
static_assert(!comparable<optional_data, std::optional<std::span<const std::byte>>>);
static_assert(comparable<optional_bandwidth, optional_channel>);
static_assert(comparable<optional_channel, bandwidth>);
static_assert(comparable<bandwidth, optional_channel>);
static_assert(comparable<optional_username, std::string_view>);
static_assert(!comparable<optional_lifetime, username>);
static_assert(!comparable<optional_lifetime, optional_username>);
static_assert(!comparable<optional_data, optional_data>);

static_assert(!optional_channel{});
static_assert(optional_channel{} != 0x4000U);
static_assert(optional_channel{0x4000} == 0x4000U);
static_assert(0x4000 == optional_channel{0x4000});
static_assert(optional_channel{} == optional_channel{});
static_assert(optional_channel{} != optional_channel{0x4000});
static_assert(optional_channel{} == std::optional<uint16_t>{});
static_assert(optional_channel{0x4000} != std::optional<uint16_t>{});
static_assert(optional_channel{0x4000} == std::optional<uint16_t>{0x4000});
static_assert(std::optional<uint16_t>{} == optional_channel{});
static_assert(std::optional<uint16_t>{0x4000} != optional_channel{});
static_assert(std::optional<uint16_t>{0x4000} == optional_channel{0x4000});
static_assert(optional_channel{} == std::optional<int>{});
static_assert(std::optional<int>{} == optional_channel{});
static_assert(std::optional<int>{0x4000} == optional_channel{0x4000});
static_assert(std::optional<std::chrono::minutes>{} == optional_lifetime{});
static_assert(optional_lifetime{60s} == std::optional<std::chrono::minutes>{1min});
static_assert(optional_channel{} == optional_bandwidth{});
static_assert(optional_channel{0x4000} != optional_bandwidth{});
static_assert(optional_channel{0x4000} == optional_bandwidth{0x4000U});
static_assert(optional_bandwidth{0x4000U} == optional_channel{0x4000});
static_assert(optional_channel{0x4000} == bandwidth{0x4000U});
static_assert(bandwidth{0x4000U} != optional_channel{});
static_assert(bandwidth{100U} == 100);
static_assert(100 == bandwidth{100U});
static_assert(optional_bandwidth{100U} == std::optional<int>{100});

static_assert(!orderable<optional_data, optional_data>);
static_assert(optional_channel{} < optional_channel{1});
static_assert(optional_channel{1} < optional_channel{2});
static_assert(optional_channel{1} < optional_bandwidth{2U});
static_assert(std::optional<int>{} < optional_channel{1});
static_assert(optional_channel{1} > std::optional<int>{});
static_assert(optional_channel{} < 0);
static_assert(optional_lifetime{60s} < 2min);
static_assert(optional_lifetime{60s} < lifetime{2min});
static_assert(lifetime{60s} < optional_lifetime{2min});
static_assert(optional_lifetime{} < lifetime{60s});
static_assert(!optional_channel{std::optional<uint16_t>{}});
static_assert(optional_channel{std::optional<uint16_t>{0x4000}} == 0x4000U);
static_assert(optional_channel{}.value_or(0x4001) == 0x4001);
static_assert(optional_channel{0x4000}.value_or(0x4001) == 0x4000);

struct optional_content
{
	turner::required<turn::xor_peer_address> xor_peer_address;
	turner::optional<turn::lifetime> lifetime{};
};

template <typename Peer>
concept designated_without_lifetime = requires(Peer value)
{
	optional_content{.xor_peer_address = value};
};

template <typename Peer>
concept designated_with_empty_lifetime = requires(Peer value)
{
	optional_content{.xor_peer_address = value, .lifetime = {}};
};

static_assert(designated_without_lifetime<turner::transport_address>);
static_assert(designated_with_empty_lifetime<turner::transport_address>);

template <auto Attribute>
concept can_flag = requires
{
	typename turner::flag<Attribute>;
};

using dont_fragment = turner::flag<turn::dont_fragment>;

static_assert(can_flag<turn::dont_fragment>);
static_assert(!can_flag<turn::lifetime>);
static_assert(!can_flag<42>);
static_assert(
	std::same_as<
		std::remove_const_t<decltype(dont_fragment::attribute)>,
		std::remove_const_t<decltype(turn::dont_fragment)>
	>
);

template <typename Field, typename Value>
concept brace_initializable = requires(Value value)
{
	Field{value};
};

template <typename Field, typename Value>
concept brace_assignable = requires(Field &field, Value value)
{
	field = {value};
};

template <typename Field>
concept dereferenceable = requires(const Field &field)
{
	*field;
};

template <typename Field>
concept has_arrow = requires(const Field &field)
{
	field.operator-> ();
};

struct to_bool
{
	operator bool () const noexcept;
};

static_assert(std::is_nothrow_default_constructible_v<dont_fragment>);
static_assert(std::is_convertible_v<bool, dont_fragment>);
static_assert(brace_initializable<dont_fragment, bool>);
static_assert(brace_assignable<dont_fragment, bool>);
static_assert(std::is_assignable_v<dont_fragment &, bool>);
static_assert(!std::is_constructible_v<dont_fragment, int>);
static_assert(!std::is_constructible_v<dont_fragment, const char *>);
static_assert(!std::is_constructible_v<dont_fragment, std::nullptr_t>);
static_assert(!std::is_constructible_v<dont_fragment, std::true_type>);
static_assert(!std::is_constructible_v<dont_fragment, to_bool>);
static_assert(!brace_initializable<dont_fragment, int>);
static_assert(!brace_assignable<dont_fragment, int>);
static_assert(!std::is_assignable_v<dont_fragment &, int>);
static_assert(!std::is_assignable_v<dont_fragment &, std::nullptr_t>);
static_assert(!std::is_assignable_v<dont_fragment &, std::true_type>);
static_assert(std::is_trivially_copyable_v<dont_fragment>);

static_assert(testable<dont_fragment>);
static_assert(!std::is_convertible_v<dont_fragment, bool>);
static_assert(!dereferenceable<dont_fragment>);
static_assert(!has_arrow<dont_fragment>);
static_assert(!comparable<dont_fragment, bool>);
static_assert(!comparable<dont_fragment, dont_fragment>);
static_assert(!dont_fragment{});
static_assert(dont_fragment{true});
static_assert(!dont_fragment{false});

struct flag_content
{
	turner::required<turn::requested_transport> requested_transport;
	turner::flag<turn::dont_fragment> dont_fragment{};
};

template <typename DontFragment>
concept designated_with_dont_fragment = requires(DontFragment value)
{
	flag_content{.requested_transport = turner::transport_protocol::udp, .dont_fragment = value};
};

static_assert(designated_with_dont_fragment<bool>);
static_assert(!designated_with_dont_fragment<int>);
static_assert(!designated_with_dont_fragment<std::true_type>);

template <auto Attribute, size_t N>
concept can_repeat = requires
{
	typename turner::repeated<Attribute, N>;
};

using peers = turner::repeated<turn::xor_peer_address, 2>;
using channels = turner::repeated<turn::channel_number, 3>;
using usernames = turner::repeated<stun::username, 2>;

static_assert(can_repeat<turn::xor_peer_address, 1>);
static_assert(!can_repeat<turn::xor_peer_address, 0>);
static_assert(!can_repeat<turn::dont_fragment, 1>);
static_assert(!can_repeat<42, 1>);
static_assert(
	std::same_as<
		std::remove_const_t<decltype(peers::attribute)>,
		std::remove_const_t<decltype(turn::xor_peer_address)>
	>
);
static_assert(std::same_as<peers::native_type, turner::transport_address>);
static_assert(peers::capacity == 2);

static_assert(std::is_nothrow_default_constructible_v<peers>);
static_assert(std::is_trivially_copyable_v<peers>);
static_assert(std::is_trivially_destructible_v<peers>);
static_assert(std::same_as<peers::const_iterator, const turner::transport_address *>);
static_assert(std::ranges::contiguous_range<const peers>);
static_assert(std::ranges::sized_range<const peers>);
static_assert(std::ranges::common_range<const peers>);

using address = turner::transport_address;
static_assert(std::is_constructible_v<peers, address>);
static_assert(std::is_constructible_v<peers, address, address>);
static_assert(!std::is_constructible_v<peers, address, address, address>);
static_assert(std::is_constructible_v<peers, const relayed &>);
static_assert(std::is_constructible_v<channels, uint16_t, const channel &>);
static_assert(!std::is_constructible_v<channels, int>);
static_assert(!std::is_constructible_v<channels, uint16_t, to_int>);
static_assert(!std::is_constructible_v<channels, const bandwidth &>);
static_assert(!std::is_constructible_v<channels, std::string_view>);
static_assert(std::is_constructible_v<usernames, const char *, std::string_view>);
static_assert(!std::is_constructible_v<peers, peers, peers>);

static_assert(!comparable<channels, channels>);
static_assert(!comparable<channels, int>);
static_assert(!testable<channels>);

constexpr uint16_t first_channel = 0x4000;
constexpr uint16_t second_channel = 0x4001;

static_assert(channels{}.empty());
static_assert(channels{first_channel, second_channel}.size() == 2);
static_assert(channels{first_channel, second_channel}[1] == second_channel);
static_assert(*(channels{first_channel, second_channel}.end() - 1) == second_channel);
static_assert(channels{}.begin() == channels{}.end());
static_assert(
	[]
	{
		channels value;
		value.push_back(0x4000);
		value.push_back(0x4001);
		const channels copy = value;
		return copy.size() == 2 && copy[0] == 0x4000 && copy[1] == 0x4001;
	}()
);
static_assert(
	[]
	{
		channels value{first_channel};
		value.push_back(second_channel);
		value.push_back(0x4002);
		int sum = 0;
		for (const auto number: value)
		{
			sum += number;
		}
		channels assigned{second_channel};
		assigned = value;
		const bool full = assigned.size() == channels::capacity && assigned[2] == 0x4002;
		assigned = {};
		return full && assigned.empty() && sum == 0x4000 + 0x4001 + 0x4002;
	}()
);

constexpr channels constant_channels{first_channel};
static_assert(constant_channels.size() == 1 && constant_channels[0] == first_channel);

constexpr usernames constant_usernames{"user", "other"sv};
static_assert(constant_usernames[1] == "other"sv);
static_assert(constant_usernames.begin()->size() == 4);

struct repeated_content
{
	turner::required<turn::requested_transport> requested_transport;
	turner::repeated<turn::xor_peer_address, 2> xor_peer_address{};
};

template <typename Value>
concept designated_with_repeated_peer = requires(Value value)
{
	repeated_content{.requested_transport = turner::transport_protocol::udp, .xor_peer_address = {value}};
};

template <typename Ip, typename Port>
concept designated_with_braced_repeated_peer = requires(Ip ip, Port port)
{
	repeated_content{.requested_transport = turner::transport_protocol::udp, .xor_peer_address = {{ip, port}}};
};

static_assert(designated_with_repeated_peer<address>);
static_assert(designated_with_repeated_peer<relayed>);
static_assert(!designated_with_repeated_peer<int>);
static_assert(std::is_constructible_v<address, pal::net::ip::address, pal::net::ip::port_type>);
static_assert(!designated_with_braced_repeated_peer<pal::net::ip::address, pal::net::ip::port_type>);

struct channels_content
{
	channels channel_number{};
};

template <typename Value>
concept designated_with_channel = requires(Value value)
{
	channels_content{.channel_number = {value}};
};

static_assert(designated_with_channel<uint16_t>);
static_assert(designated_with_channel<channel>);
static_assert(!designated_with_channel<int>);
static_assert(!designated_with_channel<bandwidth>);

TEST_CASE("field")
{
	SECTION("required")
	{
		const content value{.xor_peer_address = peer_address, .lifetime = 10min};

		SECTION("access")
		{
			CHECK(*value.xor_peer_address == peer_address);
			CHECK(value.xor_peer_address->port == peer_address.port);

			const std::chrono::seconds &native = value.lifetime;
			CHECK(native == 600s);
		}

		SECTION("comparison")
		{
			CHECK(value.xor_peer_address == peer_address);
			CHECK(value.lifetime == 600s);
			CHECK(600s == value.lifetime);
			CHECK(value.lifetime != 60s);
			CHECK(value.lifetime == value.lifetime);
			CHECK(value.lifetime != lifetime{60s});

			username name = "user";
			CHECK(name == "user"sv);
			name = "other";
			CHECK(*name == "other"sv);
			CHECK(name == "other");
			CHECK("other" == name);
			const std::string owner = "other";
			CHECK(name == owner);

			const channel number{0x4000};
			CHECK(number == 0x4000);
			CHECK(0x4000 == number);
			const transport protocol{turner::transport_protocol::udp};
			CHECK(protocol == turner::transport_protocol::udp);
			CHECK(turner::transport_protocol::udp == protocol);
		}

		SECTION("ordering")
		{
			const username name = "other";
			CHECK(name < "user"sv);

			const channel number{0x4000};
			CHECK(number < 0x4001);
			CHECK(value.lifetime < 11min);
		}

		SECTION("other attribute")
		{
			const relayed address{{peer_address.address, peer_address.port}};
			const content copy{.xor_peer_address = address, .lifetime = value.lifetime};
			CHECK(copy.xor_peer_address == address);
			CHECK(address == value.xor_peer_address);

			const username name = "other";
			const realm other = name;
			CHECK(other == name);
		}
	}

	SECTION("optional")
	{
		optional_content value{.xor_peer_address = peer_address};

		SECTION("empty")
		{
			CHECK_FALSE(value.lifetime);
			CHECK(value.lifetime != 600s);
		}

		SECTION("assignment")
		{
			value.lifetime = 10min;
			REQUIRE(value.lifetime);
			CHECK(*value.lifetime == 600s);
			CHECK(value.lifetime == 600s);
			CHECK(600s == value.lifetime);
			CHECK(value.lifetime == lifetime{600s});

			value.lifetime = {};
			CHECK_FALSE(value.lifetime);

			value.lifetime = 10min;
			value.lifetime = std::nullopt;
			CHECK_FALSE(value.lifetime);
		}

		SECTION("std::optional")
		{
			const std::optional<std::chrono::seconds> none;
			value.lifetime = none;
			CHECK_FALSE(value.lifetime);
			CHECK(value.lifetime == none);
			CHECK(none == value.lifetime);

			const std::optional<std::chrono::seconds> some = 60s;
			value.lifetime = some;
			CHECK(value.lifetime == some);
			CHECK(value.lifetime != none);
			CHECK(some == value.lifetime);
			CHECK(none != value.lifetime);
		}

		SECTION("other attribute")
		{
			const optional_relayed address{{peer_address.address, peer_address.port}};
			const optional_peer peer = address;
			REQUIRE(peer);
			CHECK(peer->port == peer_address.port);
			CHECK(peer == address);
			CHECK(peer == value.xor_peer_address);
			CHECK(optional_peer{} == optional_relayed{});
			CHECK(peer != optional_relayed{});

			optional_peer assigned;
			assigned = address;
			CHECK(assigned == address);

			const relayed required_address{{peer_address.address, peer_address.port}};
			optional_peer other;
			other = required_address;
			CHECK(other == required_address);
			CHECK(required_address == other);
		}

		SECTION("ordering")
		{
			const std::optional<std::chrono::minutes> none;
			value.lifetime = 60s;
			CHECK(value.lifetime > none);
			CHECK(none < value.lifetime);
			CHECK(value.lifetime < std::optional<std::chrono::minutes>{2min});

			const optional_channel number{1};
			CHECK(number < optional_bandwidth{2U});
			CHECK(optional_bandwidth{} < number);
			CHECK(number > optional_bandwidth{});
		}

		SECTION("value_or")
		{
			CHECK(value.lifetime.value_or(10min) == 600s);
			value.lifetime = 10min;
			CHECK(value.lifetime.value_or(1min) == 600s);

			const std::string owner = "user";
			const optional_username name;
			CHECK(name.value_or(owner) == "user"sv);
		}
	}

	SECTION("flag")
	{
		flag_content value{.requested_transport = turner::transport_protocol::udp};

		SECTION("default")
		{
			CHECK_FALSE(value.dont_fragment);
		}

		SECTION("assignment")
		{
			value.dont_fragment = true;
			CHECK(value.dont_fragment);

			value.dont_fragment = {};
			CHECK_FALSE(value.dont_fragment);
		}

		SECTION("designated initializer")
		{
			const flag_content present{.requested_transport = turner::transport_protocol::udp, .dont_fragment = true};
			CHECK(present.dont_fragment);
		}
	}

	SECTION("repeated")
	{
		repeated_content value{.requested_transport = turner::transport_protocol::udp};

		SECTION("empty")
		{
			CHECK(value.xor_peer_address.empty());
			CHECK(value.xor_peer_address.size() == 0);
			CHECK(value.xor_peer_address.begin() == value.xor_peer_address.end());
		}

		SECTION("push_back")
		{
			value.xor_peer_address.push_back(peer_address);
			value.xor_peer_address.push_back({server_address.address, server_address.port});
			REQUIRE(value.xor_peer_address.size() == 2);
			CHECK_FALSE(value.xor_peer_address.empty());
			CHECK(value.xor_peer_address[0] == peer_address);
			CHECK(value.xor_peer_address[1] == server_address);
		}

		SECTION("iteration")
		{
			value.xor_peer_address = {peer_address, server_address};

			std::vector<turner::transport_address> seen;
			for (const auto &address: value.xor_peer_address)
			{
				seen.push_back(address);
			}
			CHECK(seen == std::vector{peer_address, server_address});
			CHECK(value.xor_peer_address.begin()->port == peer_address.port);

			const std::span<const turner::transport_address> span = value.xor_peer_address;
			CHECK(span.size() == 2);
			CHECK(span[1] == server_address);
		}

		SECTION("assignment")
		{
			value.xor_peer_address = {server_address, peer_address};
			REQUIRE(value.xor_peer_address.size() == 2);
			CHECK(value.xor_peer_address[0] == server_address);
			CHECK(value.xor_peer_address[1] == peer_address);

			value.xor_peer_address = {};
			CHECK(value.xor_peer_address.empty());
		}

		SECTION("designated initializer")
		{
			const relayed relayed_address{{peer_address.address, peer_address.port}};
			const repeated_content listed
			{
				.requested_transport = turner::transport_protocol::udp,
				.xor_peer_address = {relayed_address, server_address},
			};
			REQUIRE(listed.xor_peer_address.size() == 2);
			CHECK(listed.xor_peer_address[0] == peer_address);
			CHECK(listed.xor_peer_address[1] == server_address);

			const repeated_content copy = listed;
			CHECK(copy.xor_peer_address[1] == server_address);
		}

		SECTION("string_view values")
		{
			const usernames names{"user", "other"sv};
			CHECK(names[0] == "user"sv);
			CHECK(names[1] == "other"sv);
		}
	}
}

} // namespace
