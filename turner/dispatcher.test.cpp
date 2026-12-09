#include <turner/test.hpp>
#include <turner/dispatcher.hpp>
#include <turner/error.hpp>
#include <turner/field.hpp>
#include <turner/method.hpp>
#include <turner/msturn.hpp>
#include <turner/protocol_error.hpp>
#include <turner/reader.hpp>
#include <turner/stun.hpp>
#include <turner/turn.hpp>
#include <turner/writer.hpp>
#include <catch2/catch_template_test_macros.hpp>
#include <catch2/catch_test_macros.hpp>
#include <algorithm>
#include <chrono>
#include <concepts>
#include <cstddef>
#include <span>
#include <type_traits>
#include <utility>
#include <vector>

namespace
{

using namespace std::chrono_literals;
using turner::received;
using turner_test::buffer_of;
using turner_test::parse;
using turner_test::parse_as;
using turner_test::peer_address;

template <typename Protocol, typename Message>
concept receivable = requires
{
	typename received<Protocol, Message>;
};

template <typename Received, typename Content>
concept can_succeed = requires(Received &&request, const Content &content)
{
	{ std::move(request).to_success(content) }
		-> std::same_as<turner::message_writer<typename Received::protocol_type>>;
};

template <typename Received, typename Content>
concept can_fail = requires(Received &&request, const Content &content)
{
	{ std::move(request).to_failure(content) }
		-> std::same_as<turner::message_writer<typename Received::protocol_type>>;
};

template <typename Received, typename Content>
concept can_succeed_lvalue = requires(Received &request, const Content &content)
{
	request.to_success(content);
};

template <typename Received, typename Content>
concept can_fail_lvalue = requires(Received &request, const Content &content)
{
	request.to_failure(content);
};

template <typename Received, typename Method, typename Content>
concept can_succeed_as = requires(Received &&request, const Content &content)
{
	std::move(request).template to_success<Method>(content);
};

template <typename Received, typename Method, typename Content>
concept can_fail_as = requires(Received &&request, const Content &content)
{
	std::move(request).template to_failure<Method>(content);
};

template <typename Received, typename Content>
concept can_respond_through_reader = requires(Received &&request, const Content &content)
{
	std::move(request).reader().to_response(content);
};

using allocate_request = received<turner::turn, turner::turn::allocate::request>;

static_assert(std::same_as<allocate_request::protocol_type, turner::turn>);
static_assert(std::same_as<allocate_request::method_type, turner::turn::allocate>);
static_assert(std::same_as<allocate_request::message_type, turner::turn::allocate::request>);

static_assert(!std::is_copy_constructible_v<allocate_request>);
static_assert(!std::is_copy_assignable_v<allocate_request>);
static_assert(std::is_nothrow_move_constructible_v<allocate_request>);
static_assert(std::is_nothrow_move_assignable_v<allocate_request>);

static_assert(std::same_as<
	decltype(std::declval<const allocate_request &>().operator->()),
	const turner::turn::allocate::request *
>);
static_assert(std::same_as<
	decltype(*std::declval<const allocate_request &>()),
	const turner::turn::allocate::request &
>);
static_assert(std::same_as<
	decltype(std::declval<const allocate_request &>().reader()),
	const turner::message_reader<turner::turn> &
>);

static_assert(can_succeed<allocate_request, turner::turn::allocate::success>);
static_assert(can_fail<allocate_request, turner::turn::allocate::failure>);
static_assert(!can_succeed_lvalue<allocate_request, turner::turn::allocate::success>);
static_assert(!can_fail_lvalue<allocate_request, turner::turn::allocate::failure>);
static_assert(!can_succeed<allocate_request, turner::turn::refresh::success>);
static_assert(!can_fail<allocate_request, turner::turn::refresh::failure>);
static_assert(!can_succeed_as<allocate_request, turner::turn::refresh, turner::turn::refresh::success>);
static_assert(!can_respond_through_reader<allocate_request, turner::turn::allocate::success>);

using binding_indication = received<turner::stun, turner::stun::binding::indication>;
using allocate_success = received<turner::turn, turner::turn::allocate::success>;
using allocate_failure = received<turner::turn, turner::turn::allocate::failure>;
using send_request = received<turner::msturn, turner::msturn::send_request::request>;

static_assert(!can_succeed<binding_indication, turner::stun::binding::success>);
static_assert(!can_fail<binding_indication, turner::stun::binding::failure>);
static_assert(!can_succeed<allocate_success, turner::turn::allocate::success>);
static_assert(!can_fail<allocate_success, turner::turn::allocate::failure>);
static_assert(!can_succeed<allocate_failure, turner::turn::allocate::success>);
static_assert(!can_fail<allocate_failure, turner::turn::allocate::failure>);
static_assert(!can_succeed<send_request, turner::msturn::allocate::success>);
static_assert(!can_fail<send_request, turner::msturn::allocate::failure>);

struct request_only: turner::method<turner::stun, 0x005, request_only>
{
	struct request: request_type
	{
	};
};

static_assert(!can_succeed<received<turner::stun, request_only::request>, turner::stun::binding::success>);
static_assert(!can_fail<received<turner::stun, request_only::request>, turner::stun::binding::failure>);

struct request_only_success: request_only::success_type
{
};

struct request_only_failure: request_only::failure_type
{
};

struct request_only_lookalike
{
	using request_type = request_only::request_type;
	using success = request_only_success;
	using failure = request_only_failure;
	using success_type = request_only::success_type;
	using failure_type = request_only::failure_type;
};

static_assert(!can_succeed_as<
	received<turner::stun, request_only::request>,
	request_only_lookalike,
	request_only_success
>);
static_assert(!can_fail_as<
	received<turner::stun, request_only::request>,
	request_only_lookalike,
	request_only_failure
>);

struct not_content_method: turner::method<turner::stun, 0x008, not_content_method>
{
	struct request: request_type
	{
	};

	struct success: success_type
	{
		int value;
	};

	struct failure: failure_type
	{
		turner::required<turner::msturn::lifetime> lifetime;
	};
};

static_assert(!can_succeed<received<turner::stun, not_content_method::request>, not_content_method::success>);
static_assert(!can_fail<received<turner::stun, not_content_method::request>, not_content_method::failure>);

struct hiding_method: turner::method<turner::stun, 0x006, hiding_method>
{
	struct request: request_type
	{
		turner::optional<turner::stun::realm> method_type{};
		turner::optional<turner::stun::nonce> type{};
	};

	struct success: success_type
	{
	};
};

static_assert(std::same_as<received<turner::stun, hiding_method::request>::method_type, hiding_method>);
static_assert(can_succeed<received<turner::stun, hiding_method::request>, hiding_method::success>);

struct wrong_class_method: turner::method<turner::stun, 0x007, wrong_class_method>
{
	struct request: request_type
	{
	};

	struct success
	{
		turner::required<turner::stun::xor_mapped_address> xor_mapped_address;
	};

	struct failure: success_type
	{
		turner::required<turner::stun::error_code> error_code;
	};
};

static_assert(!can_succeed<received<turner::stun, wrong_class_method::request>, wrong_class_method::success>);
static_assert(!can_fail<received<turner::stun, wrong_class_method::request>, wrong_class_method::failure>);

struct slim_allocate: turner::turn::allocate::request_type
{
	turner::required<turner::turn::requested_transport> requested_transport;
};

static_assert(can_succeed<received<turner::turn, slim_allocate>, turner::turn::allocate::success>);
static_assert(can_fail<received<turner::turn, slim_allocate>, turner::turn::allocate::failure>);

static_assert(receivable<turner::turn, turner::stun::binding::request>);
static_assert(can_succeed<received<turner::turn, turner::stun::binding::request>, turner::stun::binding::success>);
static_assert(can_fail<received<turner::turn, turner::stun::binding::request>, turner::stun::binding::failure>);
static_assert(!receivable<turner::stun, turner::turn::allocate::request>);
static_assert(!receivable<turner::stun, turner::stun::credentials>);

struct stun
{
	using protocol_type = turner::stun;
	using method = turner::stun::binding;
	static constexpr auto &request = turner_test::rfc5769::request;

	static void check (const method::request &)
	{
	}

	static method::success success ()
	{
		return {.xor_mapped_address = peer_address};
	}

	static void check (const method::success &content)
	{
		CHECK(content.xor_mapped_address == peer_address);
	}

	static method::failure failure ()
	{
		return {.error_code = turner::protocol_errc::bad_request};
	}
};

struct turn
{
	using protocol_type = turner::turn;
	using method = turner::turn::allocate;
	static constexpr auto &request = turner_test::turn_message::allocate_request;

	static void check (const method::request &content)
	{
		CHECK(content.requested_transport == turner::transport_protocol::udp);
		CHECK_FALSE(content.lifetime);
	}

	static method::success success ()
	{
		return {.lifetime = 600s, .xor_mapped_address = peer_address};
	}

	static void check (const method::success &content)
	{
		CHECK(content.lifetime == 600s);
		CHECK(content.xor_mapped_address == peer_address);
	}

	static method::failure failure ()
	{
		return {.error_code = turner::protocol_errc::bad_request};
	}
};

struct msturn
{
	using protocol_type = turner::msturn;
	using method = turner::msturn::allocate;
	static constexpr auto &request = turner_test::msturn_message::allocate_request;

	static void check (const method::request &content)
	{
		REQUIRE(content.ms_version);
		CHECK(*content.ms_version == turner::msturn::protocol_version::v4);
	}

	static method::success success ()
	{
		return {.lifetime = 600s, .xor_mapped_address = peer_address};
	}

	static void check (const method::success &content)
	{
		CHECK(content.lifetime == 600s);
		CHECK(content.xor_mapped_address == peer_address);
	}

	static method::failure failure ()
	{
		return {.error_code = turner::protocol_errc::bad_request};
	}
};

TEMPLATE_TEST_CASE("dispatcher", "", stun, turn, msturn)
{
	using Protocol = typename TestType::protocol_type;
	using method = typename TestType::method;

	SECTION("received")
	{
		auto buffer = buffer_of(TestType::request, 64);
		auto read = turner::__dispatcher::access::read<typename method::request>(parse<Protocol>(buffer));
		REQUIRE(read);
		auto &request = *read;

		CHECK(&*request == request.operator->());
		TestType::check(*request);

		const typename Protocol::transaction_id id = request.reader().transaction_id();
		CHECK(std::ranges::equal(
			id,
			std::span{TestType::request}.subspan(Protocol::transaction_id_offset, id.size())
		));

		SECTION("to_success")
		{
			const auto message = std::move(request).to_success(TestType::success()).finish();
			REQUIRE(message);

			std::vector<std::byte> copy;
			const auto response = parse_as<Protocol>(*message, copy);
			CHECK(response.type() == method::success::type);
			CHECK(response.transaction_id() == id);
			const auto success = response.template read<typename method::success>();
			REQUIRE(success);
			TestType::check(*success);
		}

		SECTION("to_failure")
		{
			const auto message = std::move(request).to_failure(TestType::failure()).finish();
			REQUIRE(message);

			std::vector<std::byte> copy;
			const auto response = parse_as<Protocol>(*message, copy);
			CHECK(response.type() == method::failure::type);
			CHECK(response.transaction_id() == id);
			const auto failure = response.template read<typename method::failure>();
			REQUIRE(failure);
			CHECK(failure->error_code == turner::protocol_errc::bad_request);
		}
	}
}

TEST_CASE("dispatcher/protocol specific")
{
	SECTION("received: braced response content")
	{
		auto buffer = buffer_of(turner_test::turn_message::allocate_request, 64);
		auto read = turner::__dispatcher::access::read<turner::turn::allocate::request>(
			parse<turner::turn>(buffer)
		);
		REQUIRE(read);

		SECTION("to_success")
		{
			const auto message = std::move(*read).to_success({
				.lifetime = 600s,
				.xor_mapped_address = peer_address,
			}).finish();
			REQUIRE(message);
		}

		SECTION("to_failure")
		{
			const auto message = std::move(*read).to_failure({
				.error_code = turner::protocol_errc::bad_request,
			}).finish();
			REQUIRE(message);
		}
	}

	SECTION("received: read failure")
	{
		auto buffer = buffer_of(turner_test::turn_message::refresh_request);
		const auto read = turner::__dispatcher::access::read<turner::turn::allocate::request>(
			parse<turner::turn>(buffer)
		);
		REQUIRE_FALSE(read);
		CHECK(read.error() == turner::errc::attribute_not_found);
	}
}

} // namespace
