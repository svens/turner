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
#include <pal/result.hpp>
#include <catch2/catch_template_test_macros.hpp>
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <concepts>
#include <cstddef>
#include <cstdint>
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
static_assert(!std::is_constructible_v<
	allocate_request,
	turner::message_reader<turner::turn>,
	const turner::turn::allocate::request &
>);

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

struct unhandled_request_mutable_error
{
	int operator() (turn_unhandled, std::error_code &) const noexcept
	{
		return 0;
	}
};

struct unhandled_request_rvalue_error
{
	int operator() (turn_unhandled, std::error_code &&) const noexcept
	{
		return 0;
	}
};

struct unhandled_request_overloaded_error
{
	long operator() (turn_unhandled, std::error_code &&) const noexcept
	{
		return 0;
	}

	int operator() (turn_unhandled, const std::error_code &) const
	{
		return 0;
	}
};

struct unhandled_other_mutable_error
{
	int operator() (const turn_reader &, std::error_code &) const noexcept
	{
		return 0;
	}
};

struct unhandled_other_rvalue_error
{
	int operator() (const turn_reader &, std::error_code &&) const noexcept
	{
		return 0;
	}
};

struct unhandled_other_overloaded_error
{
	long operator() (const turn_reader &, std::error_code &&) const noexcept
	{
		return 0;
	}

	int operator() (const turn_reader &, const std::error_code &) const
	{
		return 0;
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

template <typename Dispatcher>
concept can_dispatch = requires(const Dispatcher &dispatcher, turn_reader message)
{
	dispatcher.dispatch(message);
};

template <typename Dispatcher>
using dispatch_result = decltype(std::declval<const Dispatcher &>().dispatch(std::declval<turn_reader>()));

template <typename Dispatcher>
constexpr bool nothrow_dispatch = noexcept(std::declval<const Dispatcher &>().dispatch(std::declval<turn_reader>()));

static_assert(!can_dispatch<turn_dispatcher>);
static_assert(!can_dispatch<allocate_dispatcher>);
static_assert(!can_dispatch<unhandled_request_dispatcher>);
static_assert(!can_dispatch<unhandled_other_dispatcher>);
static_assert(can_dispatch<catch_all_dispatcher>);
static_assert(std::same_as<dispatch_result<catch_all_dispatcher>, void>);
static_assert(nothrow_dispatch<catch_all_dispatcher>);

using catch_all_first_dispatcher = decltype(
	std::declval<catch_all_dispatcher>().on<turner::turn::allocate::request>(allocate_handler{})
);
using catch_all_between_dispatcher = decltype(
	std::declval<allocate_dispatcher>()
		.on_unhandled_request(unhandled_request_handler{})
		.on<turner::turn::refresh::request>(refresh_handler{})
		.on_unhandled_other(unhandled_other_handler{})
);

static_assert(can_dispatch<catch_all_first_dispatcher>);
static_assert(can_dispatch<catch_all_between_dispatcher>);

constexpr int reference_target = 0;

constexpr auto int_handler = [](auto) noexcept
{
	return 0;
};

constexpr auto int_catch_all = [](auto, auto) noexcept
{
	return 0;
};

constexpr auto long_handler = [](auto) noexcept
{
	return 0L;
};

constexpr auto reference_handler = [](auto) noexcept -> const int &
{
	return reference_target;
};

constexpr auto reference_catch_all = [](auto, auto) noexcept -> const int &
{
	return reference_target;
};

constexpr auto throwing_int_handler = [](auto)
{
	return 0;
};

constexpr auto throwing_int_catch_all = [](auto, auto)
{
	return 0;
};

template <typename Handler, typename UnhandledRequest, typename UnhandledOther>
using allocate_catch_all_dispatcher = decltype(
	std::declval<turn_dispatcher>()
		.on<turner::turn::allocate::request>(std::declval<Handler>())
		.on_unhandled_request(std::declval<UnhandledRequest>())
		.on_unhandled_other(std::declval<UnhandledOther>())
);

using int_dispatcher = allocate_catch_all_dispatcher<
	decltype(int_handler),
	decltype(int_catch_all),
	decltype(int_catch_all)
>;
using reference_dispatcher = allocate_catch_all_dispatcher<
	decltype(reference_handler),
	decltype(reference_catch_all),
	decltype(reference_catch_all)
>;
using mismatched_dispatcher = allocate_catch_all_dispatcher<
	decltype(long_handler),
	decltype(int_catch_all),
	decltype(int_catch_all)
>;

static_assert(std::same_as<dispatch_result<int_dispatcher>, int>);
static_assert(std::same_as<dispatch_result<reference_dispatcher>, const int &>);
static_assert(!can_dispatch<mismatched_dispatcher>);
static_assert(!can_dispatch<
	allocate_catch_all_dispatcher<allocate_handler, decltype(int_catch_all), decltype(int_catch_all)>
>);
static_assert(!can_dispatch<
	allocate_catch_all_dispatcher<decltype(int_handler), decltype(int_catch_all), decltype(generic_catch_all)>
>);
static_assert(std::is_nothrow_move_constructible_v<mismatched_dispatcher>);
static_assert(can_register<mismatched_dispatcher, turner::turn::refresh::request, decltype(long_handler)>);

static_assert(nothrow_dispatch<int_dispatcher>);

struct immovable_result
{
	immovable_result () = default;
	immovable_result (immovable_result &&) = delete;
};

struct throwing_move_result
{
	throwing_move_result () = default;
	throwing_move_result (throwing_move_result &&) noexcept(false);
};

constexpr auto immovable_handler = [](auto) noexcept
{
	return immovable_result{};
};

constexpr auto immovable_catch_all = [](auto, auto) noexcept
{
	return immovable_result{};
};

constexpr auto throwing_move_handler_result = [](auto) noexcept
{
	return throwing_move_result{};
};

constexpr auto throwing_move_catch_all = [](auto, auto) noexcept
{
	return throwing_move_result{};
};

static_assert(!can_dispatch<allocate_catch_all_dispatcher<
	decltype(immovable_handler),
	decltype(immovable_catch_all),
	decltype(immovable_catch_all)
>>);
static_assert(!nothrow_dispatch<allocate_catch_all_dispatcher<
	decltype(throwing_move_handler_result),
	decltype(throwing_move_catch_all),
	decltype(throwing_move_catch_all)
>>);
static_assert(!can_register_unhandled_request<turn_dispatcher, unhandled_request_mutable_error>);
static_assert(!can_register_unhandled_request<turn_dispatcher, unhandled_request_rvalue_error>);
static_assert(!can_register_unhandled_other<turn_dispatcher, unhandled_other_mutable_error>);
static_assert(!can_register_unhandled_other<turn_dispatcher, unhandled_other_rvalue_error>);

using request_overloaded_dispatcher = allocate_catch_all_dispatcher<
	decltype(int_handler),
	unhandled_request_overloaded_error,
	decltype(int_catch_all)
>;
using other_overloaded_dispatcher = allocate_catch_all_dispatcher<
	decltype(int_handler),
	decltype(int_catch_all),
	unhandled_other_overloaded_error
>;

static_assert(std::same_as<dispatch_result<request_overloaded_dispatcher>, int>);
static_assert(!nothrow_dispatch<request_overloaded_dispatcher>);
static_assert(std::same_as<dispatch_result<other_overloaded_dispatcher>, int>);
static_assert(!nothrow_dispatch<other_overloaded_dispatcher>);
static_assert(!nothrow_dispatch<allocate_catch_all_dispatcher<
	decltype(throwing_int_handler),
	decltype(int_catch_all),
	decltype(int_catch_all)
>>);
static_assert(!nothrow_dispatch<allocate_catch_all_dispatcher<
	decltype(int_handler),
	decltype(throwing_int_catch_all),
	decltype(int_catch_all)
>>);
static_assert(!nothrow_dispatch<allocate_catch_all_dispatcher<
	decltype(int_handler),
	decltype(int_catch_all),
	decltype(throwing_int_catch_all)
>>);

template <typename Message, typename Dispatcher, typename F>
auto add_handler (Dispatcher dispatcher, F callable)
{
	return std::move(dispatcher).template on<Message>(std::move(callable));
}

struct stun
{
	using protocol_type = turner::stun;
	using method = turner::stun::binding;
	static constexpr auto &id = turner_test::stun_id;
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
	static constexpr auto &id = turner_test::stun_id;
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
	static constexpr auto &id = turner_test::msturn_id;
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

using written = pal::result<std::span<const std::byte>>;

enum class called
{
	none,
	request,
	success,
	indication,
	unhandled_request,
	unhandled_other,
};

template <typename Fixture, typename Content>
std::vector<std::byte> message_of (const Content &content)
{
	using protocol_type = typename Fixture::protocol_type;
	auto buffer = turner_test::make_buffer();
	const auto message = turner::message_writer<protocol_type>{buffer, Fixture::id, content}.finish();
	REQUIRE(message);
	return buffer_of(*message, 64);
}

template <typename Fixture>
std::vector<std::byte> header_of (uint16_t type)
{
	using protocol_type = typename Fixture::protocol_type;
	auto buffer = turner_test::make_buffer();
	const auto message = turner::message_writer<protocol_type>{buffer, Fixture::id, type}.finish();
	REQUIRE(message);
	return buffer_of(*message, 64);
}

TEMPLATE_TEST_CASE("dispatcher", "", stun, turn, msturn)
{
	using Protocol = typename TestType::protocol_type;
	using method = typename TestType::method;

	auto last = called::none;
	std::error_code last_error;
	uint16_t last_type = 0;
	auto succeed = true;

	const auto request_catch_all = [&last, &last_error](auto request, std::error_code error) -> written
	{
		last = called::unhandled_request;
		last_error = error;
		return std::move(request).to_failure({.error_code = turner::protocol_errc::bad_request}).finish();
	};

	const auto other_catch_all = [&last, &last_error, &last_type](
		const auto &message,
		std::error_code error) -> written
	{
		last = called::unhandled_other;
		last_error = error;
		last_type = message.type();
		return {};
	};

	const auto dispatcher = turner::message_dispatcher<Protocol>{}
		.template on<typename method::request>([&last, &succeed](auto request) -> written
		{
			last = called::request;
			CHECK(&*request == request.operator->());
			CHECK(request.reader().type() == method::request::type);
			TestType::check(*request);
			if (succeed)
			{
				return std::move(request).to_success(TestType::success()).finish();
			}
			return std::move(request).to_failure(TestType::failure()).finish();
		})
		.template on<typename method::success>([&last](auto success) -> written
		{
			last = called::success;
			TestType::check(*success);
			return {};
		})
		.on_unhandled_request(request_catch_all)
		.on_unhandled_other(other_catch_all);

	const auto catch_alls = turner::message_dispatcher<Protocol>{}
		.on_unhandled_request(request_catch_all)
		.on_unhandled_other(other_catch_all);

	SECTION("received")
	{
		auto buffer = buffer_of(TestType::request, 64);
		const auto message = parse<Protocol>(buffer);
		const typename Protocol::transaction_id id = message.transaction_id();

		SECTION("to_success")
		{
			const auto response = dispatcher.dispatch(message);
			CHECK(last == called::request);
			REQUIRE(response);

			std::vector<std::byte> copy;
			const auto parsed = parse_as<Protocol>(*response, copy);
			CHECK(parsed.type() == method::success::type);
			CHECK(parsed.transaction_id() == id);
			const auto success = parsed.template read<typename method::success>();
			REQUIRE(success);
			TestType::check(*success);
		}

		SECTION("to_failure")
		{
			succeed = false;
			const auto response = dispatcher.dispatch(message);
			CHECK(last == called::request);
			REQUIRE(response);

			std::vector<std::byte> copy;
			const auto parsed = parse_as<Protocol>(*response, copy);
			CHECK(parsed.type() == method::failure::type);
			CHECK(parsed.transaction_id() == id);
			const auto failure = parsed.template read<typename method::failure>();
			REQUIRE(failure);
			CHECK(failure->error_code == turner::protocol_errc::bad_request);
		}
	}

	SECTION("unhandled_request")
	{
		auto buffer = buffer_of(TestType::request, 64);
		const auto message = parse<Protocol>(buffer);
		const typename Protocol::transaction_id id = message.transaction_id();

		const auto response = catch_alls.dispatch(message);
		CHECK(last == called::unhandled_request);
		CHECK(last_error == turner::errc::unexpected_message_type);
		REQUIRE(response);

		std::vector<std::byte> copy;
		const auto parsed = parse_as<Protocol>(*response, copy);
		CHECK(parsed.type() == method::failure::type);
		CHECK(parsed.transaction_id() == id);
		const auto failure = parsed.template read<typename Protocol::error>();
		REQUIRE(failure);
		CHECK(failure->error_code == turner::protocol_errc::bad_request);
	}

	SECTION("unhandled other")
	{
		auto success = message_of<TestType>(TestType::success());
		std::ignore = catch_alls.dispatch(parse<Protocol>(success));
		CHECK(last == called::unhandled_other);
		CHECK(last_error == turner::errc::unexpected_message_type);
		CHECK(last_type == method::success::type);

		last = called::none;
		auto failure = message_of<TestType>(TestType::failure());
		std::ignore = catch_alls.dispatch(parse<Protocol>(failure));
		CHECK(last == called::unhandled_other);
		CHECK(last_error == turner::errc::unexpected_message_type);
		CHECK(last_type == method::failure::type);
	}

	SECTION("read failure")
	{
		auto success = header_of<TestType>(method::success::type);
		std::ignore = dispatcher.dispatch(parse<Protocol>(success));
		CHECK(last == called::unhandled_other);
		CHECK(last_error == turner::errc::attribute_not_found);
		CHECK(last_type == method::success::type);
	}

	SECTION("several messages")
	{
		auto request = buffer_of(TestType::request, 64);
		CHECK(dispatcher.dispatch(parse<Protocol>(request)));
		CHECK(last == called::request);

		auto success = message_of<TestType>(TestType::success());
		CHECK(dispatcher.dispatch(parse<Protocol>(success)));
		CHECK(last == called::success);

		auto failure = message_of<TestType>(TestType::failure());
		std::ignore = dispatcher.dispatch(parse<Protocol>(failure));
		CHECK(last == called::unhandled_other);
		CHECK(last_type == method::failure::type);
	}

	SECTION("catch-alls registered first")
	{
		const auto reordered = turner::message_dispatcher<Protocol>{}
			.on_unhandled_request(request_catch_all)
			.on_unhandled_other(other_catch_all)
			.template on<typename method::request>([&last](auto) -> written
			{
				last = called::request;
				return {};
			});

		auto request = buffer_of(TestType::request, 64);
		CHECK(reordered.dispatch(parse<Protocol>(request)));
		CHECK(last == called::request);

		auto success = message_of<TestType>(TestType::success());
		std::ignore = reordered.dispatch(parse<Protocol>(success));
		CHECK(last == called::unhandled_other);
		CHECK(last_error == turner::errc::unexpected_message_type);
	}

	SECTION("builder")
	{
		const bound_target target;
		auto state = std::make_unique<int>(0);
		auto request_called = false;

		auto chained = turner::message_dispatcher<Protocol>{}
			.template on<typename method::request>([&request_called](auto) noexcept
			{
				request_called = true;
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

		const auto composed = add_handler<typename method::failure>(
			std::move(chained),
			std::bind_front(
				&bound_target::template on<received<Protocol, typename method::failure>>,
				&target
			)
		);

		auto request = buffer_of(TestType::request);
		composed.dispatch(parse<Protocol>(request));
		CHECK(request_called);
	}
}

TEST_CASE("dispatcher/protocol specific")
{
	auto last = called::none;
	std::error_code last_error;

	const auto request_catch_all = [&last, &last_error](auto request, std::error_code error) -> written
	{
		last = called::unhandled_request;
		last_error = error;
		return std::move(request).to_failure({.error_code = turner::protocol_errc::bad_request}).finish();
	};

	const auto other_catch_all = [&last, &last_error](const auto &, std::error_code error) -> written
	{
		last = called::unhandled_other;
		last_error = error;
		return {};
	};

	SECTION("braced response content")
	{
		auto buffer = buffer_of(turner_test::turn_message::allocate_request, 64);
		const auto message = parse<turner::turn>(buffer);

		SECTION("to_success")
		{
			const auto response = turner::message_dispatcher<turner::turn>{}
				.on<turner::turn::allocate::request>([](auto request) -> written
				{
					return std::move(request).to_success({
						.lifetime = 600s,
						.xor_mapped_address = peer_address,
					}).finish();
				})
				.on_unhandled_request(request_catch_all)
				.on_unhandled_other(other_catch_all)
				.dispatch(message);
			REQUIRE(response);
		}

		SECTION("to_failure")
		{
			const auto response = turner::message_dispatcher<turner::turn>{}
				.on<turner::turn::allocate::request>([](auto request) -> written
				{
					return std::move(request).to_failure({
						.error_code = turner::protocol_errc::bad_request,
					}).finish();
				})
				.on_unhandled_request(request_catch_all)
				.on_unhandled_other(other_catch_all)
				.dispatch(message);
			REQUIRE(response);
		}
	}

	SECTION("read failure")
	{
		const auto dispatcher = turner::message_dispatcher<turner::turn>{}
			.on<turner::turn::allocate::request>([&last](auto) -> written
			{
				last = called::request;
				return {};
			})
			.on<turner::turn::send_indication::indication>([&last](auto) -> written
			{
				last = called::indication;
				return {};
			})
			.on_unhandled_request(request_catch_all)
			.on_unhandled_other(other_catch_all);

		SECTION("request")
		{
			auto request = header_of<turn>(turner::turn::allocate::request::type);
			std::ignore = dispatcher.dispatch(parse<turner::turn>(request));
			CHECK(last == called::unhandled_request);
			CHECK(last_error == turner::errc::attribute_not_found);
		}

		SECTION("indication")
		{
			auto indication = header_of<turn>(turner::turn::send_indication::indication::type);
			std::ignore = dispatcher.dispatch(parse<turner::turn>(indication));
			CHECK(last == called::unhandled_other);
			CHECK(last_error == turner::errc::attribute_not_found);
		}
	}

	SECTION("requests of different methods")
	{
		uint16_t handled = 0;
		const auto handler = [&handled](auto request) -> written
		{
			handled = request.reader().type();
			return {};
		};

		const auto dispatcher = turner::message_dispatcher<turner::turn>{}
			.on<turner::turn::allocate::request>(handler)
			.on<turner::turn::refresh::request>(handler)
			.on_unhandled_request(request_catch_all)
			.on_unhandled_other(other_catch_all);

		auto allocate = buffer_of(turner_test::turn_message::allocate_request, 64);
		CHECK(dispatcher.dispatch(parse<turner::turn>(allocate)));
		CHECK(handled == turner::turn::allocate::request::type);

		auto refresh = buffer_of(turner_test::turn_message::refresh_request, 64);
		CHECK(dispatcher.dispatch(parse<turner::turn>(refresh)));
		CHECK(handled == turner::turn::refresh::request::type);

		auto create_permission = buffer_of(turner_test::turn_message::create_permission_request, 64);
		CHECK(dispatcher.dispatch(parse<turner::turn>(create_permission)));
		CHECK(last == called::unhandled_request);
		CHECK(last_error == turner::errc::unexpected_message_type);
	}

	SECTION("stun method on turn")
	{
		auto request = header_of<turn>(turner::stun::binding::request::type);
		const auto response = turner::message_dispatcher<turner::turn>{}
			.on<turner::stun::binding::request>([&last](auto) -> written
			{
				last = called::request;
				return {};
			})
			.on_unhandled_request(request_catch_all)
			.on_unhandled_other(other_catch_all)
			.dispatch(parse<turner::turn>(request));
		CHECK(response);
		CHECK(last == called::request);
	}
}

} // namespace
