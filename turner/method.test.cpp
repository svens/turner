#include <turner/method.hpp>
#include <turner/attribute.hpp>
#include <turner/field.hpp>
#include <turner/msturn.hpp>
#include <turner/stun.hpp>
#include <turner/turn.hpp>
#include <concepts>
#include <cstdint>
#include <string_view>
#include <utility>

namespace
{

using turner::msturn;
using turner::stun;
using turner::turn;
using turner::usable_with;

struct binding: turner::method<stun, 0x001, binding>
{
	struct request: request_type
	{
	};

	struct success: success_type
	{
	};

	struct failure: failure_type
	{
	};

	struct indication: indication_type
	{
	};
};

static_assert(binding::request::type == 0x0001);
static_assert(binding::success::type == 0x0101);
static_assert(binding::failure::type == 0x0111);
static_assert(binding::indication::type == 0x0011);
static_assert(std::same_as<binding::request::method_type, binding>);
static_assert(std::same_as<binding::protocol_type, stun>);
static_assert(binding::method_number == 0x001);
static_assert(std::same_as<binding::request::protocol_type, stun>);

using enum turner::message_class;

static_assert(stun::message_type(0x010, request) == 0x0020);
static_assert(stun::message_type(0x080, request) == 0x0200);
static_assert(stun::message_type(0xfff, request) == 0x3eef);
static_assert(stun::message_type(0xfff, failure) == 0x3fff);

static_assert(turn::message_type(0x003, request) == 0x0003);
static_assert(turn::message_type(0x003, success) == 0x0103);
static_assert(turn::message_type(0x003, failure) == 0x0113);
static_assert(turn::message_type(0x007, indication) == 0x0017);

static_assert(msturn::message_type(0x003, request) == 0x0003);
static_assert(msturn::message_type(0x003, success) == 0x0103);
static_assert(msturn::message_type(0x003, failure) == 0x0113);
static_assert(msturn::message_type(0x004, request) == 0x0004);
static_assert(msturn::message_type(0x005, indication) == 0x0115);

struct allocate: turner::method<turn, 0x003, allocate>
{
	struct request: request_type
	{
	};
};

struct msturn_allocate: turner::method<msturn, 0x003, msturn_allocate>
{
	struct request: request_type
	{
	};
};

struct own_protocol
{
	static constexpr uint16_t max_method_number = 0x000f;

	static constexpr uint16_t message_type (uint16_t number, turner::message_class type) noexcept
	{
		return static_cast<uint16_t>(number | (std::to_underlying(type) << 8));
	}

	struct ping: turner::method<own_protocol, 0x00f, ping>
	{
		struct request: request_type
		{
		};

		struct indication: indication_type
		{
		};
	};
};

static_assert(own_protocol::ping::request::type == 0x000f);
static_assert(own_protocol::ping::indication::type == 0x010f);

struct test_protocol: stun
{
	struct echo: turner::method<test_protocol, 0x080, echo>
	{
		struct request: request_type
		{
			turner::required<stun::username> username;
			turner::optional<stun::realm> realm{};
		};

		struct success: success_type
		{
		};
	};
};

static_assert(test_protocol::echo::request::type == 0x0200);
static_assert(test_protocol::echo::success::type == 0x0300);

template <typename Username>
concept designated_echo = requires(Username username)
{
	test_protocol::echo::request{.username = username};
};

template <typename Realm>
concept designated_echo_without_username = requires(Realm realm)
{
	test_protocol::echo::request{.realm = realm};
};

static_assert(designated_echo<std::string_view>);
static_assert(!designated_echo_without_username<std::string_view>);

template <typename Protocol, uint16_t Number>
concept method_number = requires
{
	typename turner::method<Protocol, Number, void>;
};

static_assert(method_number<stun, 0x0fff>);
static_assert(!method_number<stun, 0x1000>);
static_assert(method_number<msturn, 0x00ff>);
static_assert(!method_number<msturn, 0x0100>);

static_assert(usable_with<binding, turn>);
static_assert(usable_with<binding::request, turn>);
static_assert(!usable_with<allocate, stun>);
static_assert(!usable_with<allocate::request, stun>);
static_assert(!usable_with<msturn_allocate::request, turn>);
static_assert(!usable_with<binding::request, msturn>);
static_assert(usable_with<binding::request, test_protocol>);
static_assert(usable_with<test_protocol::echo::request, test_protocol>);
static_assert(!usable_with<test_protocol::echo::request, stun>);

} // namespace
