#include <turner/method.hpp>
#include <turner/attribute.hpp>
#include <turner/field.hpp>
#include <turner/msturn.hpp>
#include <turner/stun.hpp>
#include <turner/turn.hpp>
#include <concepts>
#include <cstdint>
#include <initializer_list>
#include <string>
#include <string_view>
#include <type_traits>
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

static_assert(stun::method_number(0x0001) == 0x001);
static_assert(stun::method_number(0x0111) == 0x001);
static_assert(stun::method_number(0x3eef) == 0xfff);
static_assert(stun::method_number(0x3fff) == 0xfff);
static_assert(turn::method_number(0x0113) == 0x003);
static_assert(turn::method_number(0x0017) == 0x007);
static_assert(msturn::method_number(0x0003) == 0x003);
static_assert(msturn::method_number(0x0103) == 0x003);
static_assert(msturn::method_number(0x0010) == 0x010);
static_assert(msturn::method_number(0x0115) == 0x015);

consteval bool stun_method_number_inverts_message_type () noexcept
{
	for (uint16_t number = 0; number <= stun::max_method_number; ++number)
	{
		for (const auto type: {request, success, failure, indication})
		{
			if (stun::method_number(stun::message_type(number, type)) != number)
			{
				return false;
			}
		}
	}
	return true;
}

static_assert(stun_method_number_inverts_message_type());

consteval bool msturn_method_number_inverts_message_type () noexcept
{
	for (uint16_t number = 0; number <= msturn::max_method_number; ++number)
	{
		const uint16_t with_class_bit = number | 0x0010;
		if (msturn::method_number(msturn::message_type(number, request)) != number
			|| msturn::method_number(msturn::message_type(number, success)) != number
			|| msturn::method_number(msturn::message_type(number, failure)) != with_class_bit
			|| msturn::method_number(msturn::message_type(number, indication)) != with_class_bit)
		{
			return false;
		}
	}
	return true;
}

static_assert(msturn_method_number_inverts_message_type());

static_assert(turner::__method::response_type<stun, success>(0x0001) == 0x0101);
static_assert(turner::__method::response_type<stun, failure>(0x0001) == 0x0111);
static_assert(turner::__method::response_type<turn, success>(0x0003) == 0x0103);
static_assert(turner::__method::response_type<turn, failure>(0x0003) == 0x0113);
static_assert(turner::__method::response_type<msturn, success>(0x0003) == 0x0103);
static_assert(turner::__method::response_type<msturn, failure>(0x0003) == 0x0113);
static_assert(turner::__method::response_type<msturn, success>(0x0010) == 0x0110);
static_assert(turner::__method::response_type<msturn, failure>(0x0010) == 0x0110);

template <typename Protocol>
consteval bool derived_helpers_match_message_type () noexcept
{
	using turner::__method::is_request;
	using turner::__method::response_type;

	for (uint16_t number = 0; number <= Protocol::max_method_number; ++number)
	{
		const auto request_type = Protocol::message_type(number, request);
		if (response_type<Protocol, success>(request_type) != Protocol::message_type(number, success)
			|| response_type<Protocol, failure>(request_type) != Protocol::message_type(number, failure))
		{
			return false;
		}
		for (const auto type: {request, success, failure, indication})
		{
			if (is_request<Protocol>(Protocol::message_type(number, type)) != (type == request))
			{
				return false;
			}
		}
	}
	return true;
}

static_assert(derived_helpers_match_message_type<stun>());
static_assert(derived_helpers_match_message_type<msturn>());

static_assert(!turner::__method::is_request<stun>(0x4001));
static_assert(!turner::__method::is_request<msturn>(0x0204));

template <typename Protocol, turner::message_class Class>
concept has_response_type = requires
{
	turner::__method::response_type<Protocol, Class>(uint16_t{});
};

static_assert(has_response_type<stun, success>);
static_assert(has_response_type<msturn, failure>);
static_assert(!has_response_type<stun, request>);
static_assert(!has_response_type<stun, indication>);
static_assert(!has_response_type<msturn, request>);
static_assert(!has_response_type<msturn, indication>);

struct allocate: turner::method<turn, 0x003, allocate>
{
	struct request: request_type
	{
		turner::required<turn::requested_transport> requested_transport;
		turner::optional<turn::lifetime> lifetime{};
		turner::flag<turn::dont_fragment> dont_fragment{};
		turner::repeated<turn::xor_peer_address, 2> xor_peer_address{};
	};

	struct success: success_type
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

template <uint16_t Type>
constexpr auto numbered = turner::attribute<turn, decltype(turn::lifetime)::value_type, Type>;

template <uint16_t Type>
using numbered_field = turner::optional<numbered<Type>>;

struct standalone_content
{
	turner::required<turn::xor_peer_address> xor_peer_address;
	turner::optional<turn::lifetime> lifetime{};
};

struct empty_content
{
};

struct sixteen_fields
{
	numbered_field<0x8001> f1{};
	numbered_field<0x8002> f2{};
	numbered_field<0x8003> f3{};
	numbered_field<0x8004> f4{};
	numbered_field<0x8005> f5{};
	numbered_field<0x8006> f6{};
	numbered_field<0x8007> f7{};
	numbered_field<0x8008> f8{};
	numbered_field<0x8009> f9{};
	numbered_field<0x800a> f10{};
	numbered_field<0x800b> f11{};
	numbered_field<0x800c> f12{};
	numbered_field<0x800d> f13{};
	numbered_field<0x800e> f14{};
	numbered_field<0x800f> f15{};
	numbered_field<0x8010> f16{};
};

struct sixteen_fields_with_base: allocate::request_type
{
	numbered_field<0x8001> f1{};
	numbered_field<0x8002> f2{};
	numbered_field<0x8003> f3{};
	numbered_field<0x8004> f4{};
	numbered_field<0x8005> f5{};
	numbered_field<0x8006> f6{};
	numbered_field<0x8007> f7{};
	numbered_field<0x8008> f8{};
	numbered_field<0x8009> f9{};
	numbered_field<0x800a> f10{};
	numbered_field<0x800b> f11{};
	numbered_field<0x800c> f12{};
	numbered_field<0x800d> f13{};
	numbered_field<0x800e> f14{};
	numbered_field<0x800f> f15{};
	numbered_field<0x8010> f16{};
};

struct seventeen_flat_fields
{
	numbered_field<0x8001> f1{};
	numbered_field<0x8002> f2{};
	numbered_field<0x8003> f3{};
	numbered_field<0x8004> f4{};
	numbered_field<0x8005> f5{};
	numbered_field<0x8006> f6{};
	numbered_field<0x8007> f7{};
	numbered_field<0x8008> f8{};
	numbered_field<0x8009> f9{};
	numbered_field<0x800a> f10{};
	numbered_field<0x800b> f11{};
	numbered_field<0x800c> f12{};
	numbered_field<0x800d> f13{};
	numbered_field<0x800e> f14{};
	numbered_field<0x800f> f15{};
	numbered_field<0x8010> f16{};
	numbered_field<0x8011> f17{};
};

struct duplicate_attribute
{
	turner::required<turn::lifetime> lifetime;
	turner::optional<turn::lifetime> other_lifetime{};
};

struct trailing_int
{
	turner::required<turn::lifetime> lifetime;
	int other;
};

struct leading_int
{
	int other;
	turner::required<turn::lifetime> lifetime;
};

struct string_member
{
	turner::required<turn::lifetime> lifetime;
	std::string other;
};

struct foreign_empty
{
};

struct with_foreign_empty: foreign_empty
{
	turner::required<turn::lifetime> lifetime;
};

struct with_foreign_fields: standalone_content
{
	turner::optional<turn::realm> realm{};
};

struct with_two_bases: allocate::request_type, foreign_empty
{
	turner::required<turn::lifetime> lifetime;
};

struct derived_empty: allocate::request
{
};

struct derived_with_field: allocate::request
{
	turner::optional<turn::realm> realm{};
};

struct method_tag: allocate::request_type
{
};

struct derived_from_tag: method_tag
{
	turner::required<turn::lifetime> lifetime;
};

struct required_aggregate_native
{
	turner::required<turner::msturn::ms_sequence_number> sequence_number;
};

struct optional_aggregate_native
{
	turner::optional<turner::msturn::ms_sequence_number> sequence_number{};
};

struct repeated_aggregate_native
{
	turner::repeated<turner::msturn::ms_sequence_number, 2> sequence_number{};
};

class not_aggregate
{
public:

	not_aggregate () noexcept = default;

	turner::optional<turn::lifetime> lifetime{};
};

static_assert(turner::message_content<standalone_content>);
static_assert(!turner::message_content<empty_content>);
static_assert(!turner::message_content<std::remove_const_t<decltype(stun::username)>>);
static_assert(!turner::message_content<stun::fingerprint_type>);
static_assert(!turner::message_content<std::remove_const_t<decltype(turner::attributes<stun::username, stun::realm>)>>);
static_assert(turner::message_content<allocate::request>);
static_assert(turner::message_content<allocate::success>);
static_assert(turner::message_content<sixteen_fields>);
static_assert(turner::message_content<sixteen_fields_with_base>);
static_assert(!turner::message_content<seventeen_flat_fields>);
static_assert(!turner::message_content<duplicate_attribute>);
static_assert(!turner::message_content<trailing_int>);
static_assert(!turner::message_content<leading_int>);
static_assert(!turner::message_content<string_member>);
static_assert(!turner::message_content<with_foreign_empty>);
static_assert(!turner::message_content<with_foreign_fields>);
static_assert(!turner::message_content<with_two_bases>);
static_assert(!turner::message_content<derived_empty>);
static_assert(!turner::message_content<derived_with_field>);
static_assert(!turner::message_content<derived_from_tag>);
static_assert(turner::message_content<required_aggregate_native>);
static_assert(turner::message_content<optional_aggregate_native>);
static_assert(turner::message_content<repeated_aggregate_native>);
static_assert(!turner::message_content<not_aggregate>);
static_assert(!turner::message_content<int>);
static_assert(!turner::message_content<turner::required<turn::lifetime>>);

} // namespace
