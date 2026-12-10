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
#include <functional>
#include <memory>
#include <span>
#include <system_error>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

namespace
{

using namespace std::chrono_literals;
using turner::received;
using turner::unhandled_request;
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
static_assert(!std::is_constructible_v<allocate_request, turner::message_reader<turner::turn>>);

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

using stun_unhandled = unhandled_request<turner::stun>;
using turn_unhandled = unhandled_request<turner::turn>;
using msturn_unhandled = unhandled_request<turner::msturn>;

static_assert(std::same_as<turn_unhandled::protocol_type, turner::turn>);
static_assert(!std::is_copy_constructible_v<turn_unhandled>);
static_assert(!std::is_copy_assignable_v<turn_unhandled>);
static_assert(std::is_nothrow_move_constructible_v<turn_unhandled>);
static_assert(std::is_nothrow_move_assignable_v<turn_unhandled>);
static_assert(!std::is_constructible_v<turn_unhandled, turner::message_reader<turner::turn>>);
static_assert(std::same_as<
	decltype(std::declval<const turn_unhandled &>().reader()),
	const turner::message_reader<turner::turn> &
>);

static_assert(can_fail<stun_unhandled, turner::stun::error>);
static_assert(can_fail<turn_unhandled, turner::stun::error>);
static_assert(can_fail<msturn_unhandled, turner::msturn::error>);
static_assert(!can_fail_lvalue<turn_unhandled, turner::stun::error>);
static_assert(!can_fail<turn_unhandled, turner::turn::allocate::failure>);
static_assert(!can_fail<stun_unhandled, turner::stun::error_details>);
static_assert(!can_fail<msturn_unhandled, turner::stun::error>);
static_assert(!can_fail<stun_unhandled, turner::msturn::error>);
static_assert(noexcept(std::declval<const turn_unhandled &>().reader()));
static_assert(noexcept(std::declval<turn_unhandled>().to_failure(std::declval<const turner::stun::error &>())));

template <typename Dispatcher, typename Message, typename F>
concept can_register = requires(Dispatcher &&dispatcher, F &&callable)
{
	std::move(dispatcher).template on<Message>(std::forward<F>(callable));
};

template <typename Dispatcher, typename Message, typename F>
concept can_register_lvalue = requires(Dispatcher &dispatcher, F &&callable)
{
	dispatcher.template on<Message>(std::forward<F>(callable));
};

template <typename Dispatcher, typename F>
concept can_register_unhandled_request = requires(Dispatcher &&dispatcher, F &&callable)
{
	std::move(dispatcher).on_unhandled_request(std::forward<F>(callable));
};

template <typename Dispatcher, typename F>
concept can_register_unhandled_request_lvalue = requires(Dispatcher &dispatcher, F &&callable)
{
	dispatcher.on_unhandled_request(std::forward<F>(callable));
};

template <typename Dispatcher, typename F>
concept can_register_unhandled_other = requires(Dispatcher &&dispatcher, F &&callable)
{
	std::move(dispatcher).on_unhandled_other(std::forward<F>(callable));
};

template <typename Dispatcher, typename F>
concept can_register_unhandled_other_lvalue = requires(Dispatcher &dispatcher, F &&callable)
{
	dispatcher.on_unhandled_other(std::forward<F>(callable));
};

using turn_reader = turner::message_reader<turner::turn>;

struct allocate_handler
{
	void operator() (allocate_request) const noexcept
	{
	}
};

struct refresh_handler
{
	void operator() (received<turner::turn, turner::turn::refresh::request>) const noexcept
	{
	}
};

struct mutable_handler
{
	int calls = 0;

	void operator() (allocate_request) noexcept
	{
		++calls;
	}
};

struct move_only_handler
{
	std::unique_ptr<int> state;

	void operator() (allocate_request) const noexcept
	{
	}
};

struct throwing_copy_handler
{
	throwing_copy_handler () = default;
	throwing_copy_handler (const throwing_copy_handler &) noexcept(false);

	void operator() (allocate_request) const noexcept
	{
	}

	void operator() (turn_unhandled, std::error_code) const noexcept
	{
	}

	void operator() (const turn_reader &, std::error_code) const noexcept
	{
	}
};

struct throwing_move_handler
{
	throwing_move_handler () = default;
	throwing_move_handler (const throwing_move_handler &) noexcept = default;
	throwing_move_handler (throwing_move_handler &&) noexcept(false);

	void operator() (allocate_request) const noexcept
	{
	}

	void operator() (turn_unhandled, std::error_code) const noexcept
	{
	}

	void operator() (const turn_reader &, std::error_code) const noexcept
	{
	}
};

struct throwing_copy_nothrow_move_handler
{
	throwing_copy_nothrow_move_handler () = default;
	throwing_copy_nothrow_move_handler (const throwing_copy_nothrow_move_handler &) noexcept(false);
	throwing_copy_nothrow_move_handler (throwing_copy_nothrow_move_handler &&) noexcept = default;

	void operator() (allocate_request) const noexcept
	{
	}
};

struct bound_target
{
	template <typename Received>
	void on (Received) const noexcept
	{
	}
};

constexpr auto generic_handler = [](auto) noexcept
{
};

using allocate_function = void (allocate_request) noexcept;

using turn_dispatcher = turner::message_dispatcher<turner::turn>;
using allocate_dispatcher = decltype(
	std::declval<turn_dispatcher>().on<turner::turn::allocate::request>(allocate_handler{})
);
using bound_allocate = decltype(
	std::bind_front(&bound_target::on<allocate_request>, std::declval<const bound_target *>())
);

static_assert(std::is_nothrow_default_constructible_v<turn_dispatcher>);
static_assert(!std::same_as<allocate_dispatcher, turn_dispatcher>);
static_assert(!std::is_default_constructible_v<allocate_dispatcher>);
static_assert(std::is_nothrow_move_constructible_v<allocate_dispatcher>);
static_assert(noexcept(std::declval<turn_dispatcher>().on<turner::turn::allocate::request>(allocate_handler{})));

static_assert(can_register<turn_dispatcher, turner::turn::allocate::request, allocate_handler>);
static_assert(can_register<allocate_dispatcher, turner::turn::refresh::request, refresh_handler>);
static_assert(!can_register_lvalue<turn_dispatcher, turner::turn::allocate::request, allocate_handler>);

struct binding_alias: turner::method<turner::stun, 0x001, binding_alias>
{
	struct request: request_type
	{
	};
};

struct msturn_shared_type: turner::method<turner::msturn, 0x021, msturn_shared_type>
{
	struct request: request_type
	{
	};

	struct failure: failure_type
	{
		turner::required<turner::msturn::error_code> error_code;
	};

	struct indication: indication_type
	{
	};
};

using binding_dispatcher = decltype(
	std::declval<turner::message_dispatcher<turner::stun>>().on<turner::stun::binding::request>(generic_handler)
);
using msturn_failure_dispatcher = decltype(
	std::declval<turner::message_dispatcher<turner::msturn>>().on<msturn_shared_type::failure>(generic_handler)
);
using hiding_dispatcher = decltype(
	std::declval<turner::message_dispatcher<turner::stun>>().on<hiding_method::request>(generic_handler)
);

static_assert(!can_register<allocate_dispatcher, turner::turn::allocate::request, allocate_handler>);
static_assert(!can_register<allocate_dispatcher, slim_allocate, decltype(generic_handler)>);
static_assert(!can_register<binding_dispatcher, binding_alias::request, decltype(generic_handler)>);
static_assert(can_register<binding_dispatcher, turner::stun::binding::success, decltype(generic_handler)>);
static_assert(!can_register<msturn_failure_dispatcher, msturn_shared_type::indication, decltype(generic_handler)>);
static_assert(!can_register<hiding_dispatcher, hiding_method::request, decltype(generic_handler)>);
static_assert(can_register<hiding_dispatcher, hiding_method::success, decltype(generic_handler)>);

static_assert(can_register<turn_dispatcher, turner::stun::binding::request, decltype(generic_handler)>);
static_assert(!can_register<
	turner::message_dispatcher<turner::stun>,
	turner::turn::allocate::request,
	decltype(generic_handler)
>);
static_assert(!can_register<
	turner::message_dispatcher<turner::stun>,
	turner::stun::credentials,
	decltype(generic_handler)
>);

static_assert(can_register<turn_dispatcher, turner::turn::allocate::request, decltype(generic_handler)>);
static_assert(can_register<turn_dispatcher, turner::turn::allocate::request, bound_allocate>);
static_assert(can_register<turn_dispatcher, turner::turn::allocate::request, move_only_handler>);
static_assert(can_register<turn_dispatcher, turner::turn::allocate::request, allocate_handler &>);
static_assert(can_register<turn_dispatcher, turner::turn::allocate::request, const allocate_handler &>);
static_assert(can_register<turn_dispatcher, turner::turn::allocate::request, allocate_function &>);
static_assert(can_register<turn_dispatcher, turner::turn::allocate::request, allocate_function *>);
static_assert(!can_register<turn_dispatcher, turner::turn::allocate::request, refresh_handler>);
static_assert(!can_register<
	turn_dispatcher,
	turner::turn::allocate::request,
	decltype(&allocate_request::reader)
>);
static_assert(!can_register<turn_dispatcher, turner::turn::allocate::request, mutable_handler>);
static_assert(!can_register<turn_dispatcher, turner::turn::allocate::request, throwing_copy_handler &>);
static_assert(!can_register<turn_dispatcher, turner::turn::allocate::request, throwing_move_handler &>);
static_assert(can_register<turn_dispatcher, turner::turn::allocate::request, throwing_copy_nothrow_move_handler>);
static_assert(!can_register<
	turn_dispatcher,
	turner::turn::allocate::request,
	throwing_copy_nothrow_move_handler &
>);
static_assert(!can_register<turn_dispatcher, turner::turn::allocate, decltype(generic_handler)>);

using allocate_refresh_dispatcher = decltype(
	std::declval<allocate_dispatcher>().on<turner::turn::refresh::request>(refresh_handler{})
);

static_assert(!can_register<allocate_refresh_dispatcher, turner::turn::allocate::request, allocate_handler>);
static_assert(!can_register<allocate_refresh_dispatcher, turner::turn::refresh::request, refresh_handler>);

struct unhandled_request_handler
{
	void operator() (turn_unhandled, std::error_code) const noexcept
	{
	}
};

struct unhandled_other_handler
{
	void operator() (const turn_reader &, std::error_code) const noexcept
	{
	}
};

struct unhandled_request_without_error
{
	void operator() (turn_unhandled) const noexcept
	{
	}
};

struct unhandled_request_as_received
{
	void operator() (allocate_request, std::error_code) const noexcept
	{
	}
};

struct mutable_unhandled_request_handler
{
	void operator() (turn_unhandled, std::error_code) noexcept
	{
	}
};

struct unhandled_other_without_error
{
	void operator() (const turn_reader &) const noexcept
	{
	}
};

struct unhandled_other_mutable_reader
{
	void operator() (turn_reader &, std::error_code) const noexcept
	{
	}
};

struct unhandled_other_rvalue_reader
{
	void operator() (turn_reader &&, std::error_code) const noexcept
	{
	}
};

struct mutable_unhandled_other_handler
{
	void operator() (const turn_reader &, std::error_code) noexcept
	{
	}
};

constexpr auto generic_catch_all = [](auto, auto) noexcept
{
};

using unhandled_request_dispatcher = decltype(
	std::declval<turn_dispatcher>().on_unhandled_request(unhandled_request_handler{})
);
using unhandled_other_dispatcher = decltype(
	std::declval<turn_dispatcher>().on_unhandled_other(unhandled_other_handler{})
);
using catch_all_dispatcher = decltype(
	std::declval<unhandled_request_dispatcher>().on_unhandled_other(unhandled_other_handler{})
);

static_assert(noexcept(std::declval<turn_dispatcher>().on_unhandled_request(unhandled_request_handler{})));
static_assert(noexcept(std::declval<turn_dispatcher>().on_unhandled_other(unhandled_other_handler{})));

static_assert(can_register_unhandled_request<turn_dispatcher, unhandled_request_handler>);
static_assert(can_register_unhandled_request<allocate_dispatcher, unhandled_request_handler>);
static_assert(can_register_unhandled_request<unhandled_other_dispatcher, unhandled_request_handler>);
static_assert(!can_register_unhandled_request<unhandled_request_dispatcher, unhandled_request_handler>);
static_assert(!can_register_unhandled_request<catch_all_dispatcher, unhandled_request_handler>);
static_assert(!can_register_unhandled_request_lvalue<turn_dispatcher, unhandled_request_handler>);
static_assert(can_register_unhandled_request<turn_dispatcher, decltype(generic_catch_all)>);
static_assert(!can_register_unhandled_request<turn_dispatcher, unhandled_request_without_error>);
static_assert(!can_register_unhandled_request<turn_dispatcher, unhandled_request_as_received>);
static_assert(!can_register_unhandled_request<turn_dispatcher, mutable_unhandled_request_handler>);
static_assert(!can_register_unhandled_request<turn_dispatcher, unhandled_other_handler>);
static_assert(!can_register_unhandled_request<turn_dispatcher, throwing_copy_handler &>);
static_assert(!can_register_unhandled_request<turn_dispatcher, throwing_move_handler &>);

static_assert(can_register_unhandled_other<turn_dispatcher, unhandled_other_handler>);
static_assert(can_register_unhandled_other<allocate_dispatcher, unhandled_other_handler>);
static_assert(can_register_unhandled_other<unhandled_request_dispatcher, unhandled_other_handler>);
static_assert(!can_register_unhandled_other<unhandled_other_dispatcher, unhandled_other_handler>);
static_assert(!can_register_unhandled_other<catch_all_dispatcher, unhandled_other_handler>);
static_assert(!can_register_unhandled_other_lvalue<turn_dispatcher, unhandled_other_handler>);
static_assert(can_register_unhandled_other<turn_dispatcher, decltype(generic_catch_all)>);
static_assert(!can_register_unhandled_other<turn_dispatcher, unhandled_other_without_error>);
static_assert(!can_register_unhandled_other<turn_dispatcher, unhandled_other_mutable_reader>);
static_assert(!can_register_unhandled_other<turn_dispatcher, unhandled_other_rvalue_reader>);
static_assert(!can_register_unhandled_other<turn_dispatcher, mutable_unhandled_other_handler>);
static_assert(!can_register_unhandled_other<turn_dispatcher, unhandled_request_handler>);
static_assert(!can_register_unhandled_other<turn_dispatcher, throwing_copy_handler &>);
static_assert(!can_register_unhandled_other<turn_dispatcher, throwing_move_handler &>);

static_assert(can_register<catch_all_dispatcher, turner::turn::allocate::request, allocate_handler>);
static_assert(can_register_unhandled_other<
	decltype(std::declval<turn_dispatcher>().on_unhandled_request(generic_catch_all)),
	decltype(generic_catch_all)
>);

template <typename Message, typename Dispatcher, typename F>
auto add_handler (Dispatcher dispatcher, F callable)
{
	return std::move(dispatcher).template on<Message>(std::move(callable));
}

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

	SECTION("unhandled_request")
	{
		auto buffer = buffer_of(TestType::request, 64);
		auto request = turner::__dispatcher::access::unhandled(parse<Protocol>(buffer));

		const typename Protocol::transaction_id id = request.reader().transaction_id();
		CHECK(std::ranges::equal(
			id,
			std::span{TestType::request}.subspan(Protocol::transaction_id_offset, id.size())
		));

		const auto message = std::move(request).to_failure({
			.error_code = turner::protocol_errc::bad_request,
		}).finish();
		REQUIRE(message);

		std::vector<std::byte> copy;
		const auto response = parse_as<Protocol>(*message, copy);
		CHECK(response.type() == method::failure::type);
		CHECK(response.transaction_id() == id);
		const auto failure = response.template read<typename Protocol::error>();
		REQUIRE(failure);
		CHECK(failure->error_code == turner::protocol_errc::bad_request);
	}

	SECTION("builder")
	{
		const bound_target target;
		auto state = std::make_unique<int>(0);

		auto chained = turner::message_dispatcher<Protocol>{}
			.template on<typename method::request>([&target](auto) noexcept
			{
				std::ignore = target;
			})
			.template on<typename method::success>([state = std::move(state)](auto) noexcept
			{
			})
			.on_unhandled_request([](auto, std::error_code) noexcept
			{
			})
			.on_unhandled_other([](const auto &, std::error_code) noexcept
			{
			});

		std::ignore = add_handler<typename method::failure>(
			std::move(chained),
			std::bind_front(
				&bound_target::template on<received<Protocol, typename method::failure>>,
				&target
			)
		);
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
