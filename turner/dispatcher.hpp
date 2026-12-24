#pragma once

/**
 * \file turner/dispatcher.hpp
 * Message dispatcher
 */

#include <turner/error.hpp>
#include <turner/method.hpp>
#include <turner/reader.hpp>
#include <turner/writer.hpp>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <system_error>
#include <tuple>
#include <type_traits>
#include <utility>

namespace turner
{

template <typename Protocol, typename... H>
class message_dispatcher;

namespace __dispatcher
{

template <typename Protocol, typename Message, typename Method>
concept has_success = std::same_as<__message_content::base_of<Message>, typename Method::request_type>
	&& message_content<typename Method::success>
	&& __message_content::usable<typename Method::success, Protocol>
	&& std::same_as<__message_content::base_of<typename Method::success>, typename Method::success_type>;

template <typename Protocol, typename Message, typename Method>
concept has_failure = std::same_as<__message_content::base_of<Message>, typename Method::request_type>
	&& message_content<typename Method::failure>
	&& __message_content::usable<typename Method::failure, Protocol>
	&& std::same_as<__message_content::base_of<typename Method::failure>, typename Method::failure_type>;

} // namespace __dispatcher

/**
 * \a Message read from validated \a Protocol message, with the message reader. Move-only. Refers to content held by
 * message_dispatcher::dispatch(), valid until the callable it is passed to returns.
 */
template <typename Protocol, typename Message>
	requires message_content<Message>
		&& __message_content::has_method_message<Message>
		&& __message_content::usable<Message, Protocol>
class received
{
public:

	/// Protocol the message was parsed as
	using protocol_type = Protocol;

	/// Method of \a Message
	using method_type = typename __message_content::base_of<Message>::method_type;

	/// Message content type
	using message_type = Message;

	/// Move-construct
	received (received &&) noexcept = default;

	/// Move-assign
	received &operator= (received &&) noexcept = default;

	/// Return content, for member access
	[[nodiscard]] const Message *operator-> () const noexcept
	{
		return content_;
	}

	/// Return content
	[[nodiscard]] const Message &operator* () const noexcept
	{
		return *content_;
	}

	/// Return reader of the message
	[[nodiscard]] const message_reader<Protocol> &reader () const noexcept
	{
		return reader_;
	}

	/// Turn request into writer of its \c method_type success response with attributes of \a content written, as
	/// message_reader::to_response(); its preconditions apply. Received and everything read from it are invalid
	/// after the call.
	template <typename Method = method_type>
		requires std::same_as<Method, method_type>
			&& __dispatcher::has_success<Protocol, Message, Method>
	[[nodiscard]] message_writer<Protocol> to_success (const typename Method::success &content) && noexcept
	{
		return std::move(reader_).to_response(content);
	}

	/// As to_success(const typename Method::success &), with the response written into \a target, as
	/// message_reader::to_response(std::span<std::byte>, const Content &)
	template <typename Method = method_type>
		requires std::same_as<Method, method_type>
			&& __dispatcher::has_success<Protocol, Message, Method>
	[[nodiscard]] message_writer<Protocol> to_success (
		std::span<std::byte> target,
		const typename Method::success &content) && noexcept
	{
		return std::move(reader_).to_response(target, content);
	}

	/// Turn request into writer of its \c method_type failure response with attributes of \a content written, as
	/// message_reader::to_response(); its preconditions apply. Received and everything read from it are invalid
	/// after the call.
	template <typename Method = method_type>
		requires std::same_as<Method, method_type>
			&& __dispatcher::has_failure<Protocol, Message, Method>
	[[nodiscard]] message_writer<Protocol> to_failure (const typename Method::failure &content) && noexcept
	{
		return std::move(reader_).to_response(content);
	}

	/// As to_failure(const typename Method::failure &), with the response written into \a target, as
	/// message_reader::to_response(std::span<std::byte>, const Content &)
	template <typename Method = method_type>
		requires std::same_as<Method, method_type>
			&& __dispatcher::has_failure<Protocol, Message, Method>
	[[nodiscard]] message_writer<Protocol> to_failure (
		std::span<std::byte> target,
		const typename Method::failure &content) && noexcept
	{
		return std::move(reader_).to_response(target, content);
	}

private:

	message_reader<Protocol> reader_;
	const Message *content_;

	received (const message_reader<Protocol> &reader, const Message &content) noexcept
		: reader_{reader}
		, content_{&content}
	{
	}

	template <typename, typename...>
	friend class message_dispatcher;
};

/**
 * Request of \a Protocol that no callable registered with message_dispatcher::on() handled, with the message
 * reader. Move-only.
 */
template <typename Protocol>
class unhandled_request
{
public:

	/// Protocol the message was parsed as
	using protocol_type = Protocol;

	/// Move-construct
	unhandled_request (unhandled_request &&) noexcept = default;

	/// Move-assign
	unhandled_request &operator= (unhandled_request &&) noexcept = default;

	/// Return reader of the message
	[[nodiscard]] const message_reader<Protocol> &reader () const noexcept
	{
		return reader_;
	}

	/// Turn request into writer of its failure response with attributes of \a content written, as
	/// message_reader::to_response(); its preconditions apply. Further attributes are appended with
	/// message_writer::write(). Unhandled request and everything read from it are invalid after the call.
	[[nodiscard]] message_writer<Protocol> to_failure (const typename Protocol::error &content) && noexcept
	{
		return std::move(reader_).template to_response<message_class::failure>(content);
	}

	/// As to_failure(const typename Protocol::error &), with the response written into \a target, as
	/// message_reader::to_response(std::span<std::byte>, const Content &)
	[[nodiscard]] message_writer<Protocol> to_failure (
		std::span<std::byte> target,
		const typename Protocol::error &content) && noexcept
	{
		return std::move(reader_).template to_response<message_class::failure>(target, content);
	}

private:

	message_reader<Protocol> reader_;

	explicit unhandled_request (const message_reader<Protocol> &reader) noexcept
		: reader_{reader}
	{
	}

	template <typename, typename...>
	friend class message_dispatcher;
};

namespace __dispatcher
{

struct unhandled_request_tag;
struct unhandled_other_tag;

template <typename Message>
constexpr int key = __message_content::base_of<Message>::type;

template <>
inline constexpr int key<unhandled_request_tag> = -1;

template <>
inline constexpr int key<unhandled_other_tag> = -2;

template <typename Message, typename F>
struct handler
{
	using message_type = Message;

	static constexpr int key = __dispatcher::key<Message>;

	F callable;
};

template <typename Message, typename... H>
constexpr bool registered = ((H::key == key<Message>) || ...);

template <typename Tag, typename... H>
consteval size_t index_of () noexcept
{
	size_t index = 0;
	std::ignore = ((H::key == key<Tag> || (++index, false)) || ...);
	return index;
}

template <typename F>
concept storable = std::is_nothrow_constructible_v<std::decay_t<F>, F>
	&& std::is_nothrow_move_constructible_v<std::decay_t<F>>;

template <typename F, typename... Args>
struct invocation_of
{
	using result_type = std::invoke_result_t<const F &, Args...>;
	static constexpr bool nothrow = std::is_nothrow_invocable_v<const F &, Args...>;
};

template <typename Protocol, typename H>
struct invocation;

template <typename Protocol, typename Message, typename F>
struct invocation<Protocol, handler<Message, F>>: invocation_of<F, received<Protocol, Message>>
{
};

template <typename Protocol, typename F>
struct invocation<Protocol, handler<unhandled_request_tag, F>>
	: invocation_of<F, unhandled_request<Protocol>, const std::error_code &>
{
};

template <typename Protocol, typename F>
struct invocation<Protocol, handler<unhandled_other_tag, F>>
	: invocation_of<F, const message_reader<Protocol> &, const std::error_code &>
{
};

template <typename Protocol, typename... H>
struct result
{
	using type = void;

	static constexpr bool valid = false;
};

template <typename Protocol, typename First, typename... H>
	requires (std::same_as<
		typename invocation<Protocol, First>::result_type,
		typename invocation<Protocol, H>::result_type
	> && ...)
	&& (std::is_void_v<typename invocation<Protocol, First>::result_type>
		|| std::is_reference_v<typename invocation<Protocol, First>::result_type>
		|| std::is_move_constructible_v<typename invocation<Protocol, First>::result_type>)
struct result<Protocol, First, H...>
{
	using type = typename invocation<Protocol, First>::result_type;

	static constexpr bool valid = true;
};

template <typename F>
struct deferred
{
	F &f;

	operator std::invoke_result_t<F &> () const noexcept(std::is_nothrow_invocable_v<F &>)
	{
		return f();
	}
};

template <typename Result>
class result_slot
{
public:

	template <typename F>
	void emplace (F &&f) noexcept(std::is_nothrow_invocable_v<F &>)
	{
		value_.emplace(deferred<std::remove_reference_t<F>>{f});
	}

	[[nodiscard]] Result take () noexcept(std::is_nothrow_move_constructible_v<Result>)
	{
		// NOLINTNEXTLINE(bugprone-unchecked-optional-access)
		return std::move(*value_);
	}

private:

	std::optional<Result> value_;
};

template <>
class result_slot<void>
{
public:

	template <typename F>
	void emplace (F &&f) noexcept(std::is_nothrow_invocable_v<F>)
	{
		std::forward<F>(f)();
	}

	void take () const noexcept
	{
	}
};

template <typename Result>
	requires std::is_reference_v<Result>
class result_slot<Result>
{
public:

	template <typename F>
	void emplace (F &&f) noexcept(std::is_nothrow_invocable_v<F>)
	{
		auto &&value = std::forward<F>(f)();
		value_ = std::addressof(value);
	}

	[[nodiscard]] Result take () const noexcept
	{
		return static_cast<Result>(*value_);
	}

private:

	std::remove_reference_t<Result> *value_ = nullptr;
};

} // namespace __dispatcher

/**
 * Dispatcher of \a Protocol messages to callables: start with an empty <tt>message_dispatcher\<Protocol\>{}</tt>,
 * register a callable per message with on(), and catch-all callables with on_unhandled_request() and
 * on_unhandled_other(), then pass each message to dispatch(). \a H are the registered callables, added by these
 * functions only.
 */
template <typename Protocol, typename... H>
class message_dispatcher
{
	template <typename Message, typename F>
	using with = message_dispatcher<Protocol, H..., __dispatcher::handler<Message, std::decay_t<F>>>;

	using result_type = typename __dispatcher::result<Protocol, H...>::type;

	static constexpr bool nothrow = (__dispatcher::invocation<Protocol, H>::nothrow && ...)
		&& (std::is_void_v<result_type>
			|| std::is_reference_v<result_type>
			|| std::is_nothrow_move_constructible_v<result_type>);

public:

	/// Construct dispatcher with no callables
	message_dispatcher () noexcept
		requires (sizeof...(H) == 0)
	= default;

	/// Return dispatcher that also calls \a callable with received<Protocol, Message> for \a Message. Fails to
	/// compile if \a Message is not readable as message of \a Protocol, if a message of the same message type is
	/// registered already, if \a callable is not callable as const with received<Protocol, Message>, or if
	/// constructing or moving \a callable may throw.
	template <typename Message, typename F>
		requires requires
			{
				typename received<Protocol, Message>;
			}
			&& requires(const std::decay_t<F> &f, received<Protocol, Message> r)
			{
				f(std::move(r));
			}
			&& __dispatcher::storable<F>
			&& (!__dispatcher::registered<Message, H...>)
	[[nodiscard]] with<Message, F> on (F &&callable) && noexcept
	{
		return with<Message, F>
		{
			std::in_place,
			std::move(std::get<H>(handlers_))...,
			std::forward<F>(callable)
		};
	}

	/// Return dispatcher that also calls \a callable with unhandled_request<Protocol> and the error for a request
	/// no on() callable handled: its message type is not registered or reading its content failed. Fails to
	/// compile if registered already, if \a callable is not callable as const with unhandled_request<Protocol> and
	/// <tt>const std::error_code &</tt>, or if constructing or moving \a callable may throw.
	template <typename F>
		requires requires(const std::decay_t<F> &f, unhandled_request<Protocol> r, const std::error_code e)
			{
				f(std::move(r), e);
			}
			&& __dispatcher::storable<F>
			&& (!__dispatcher::registered<__dispatcher::unhandled_request_tag, H...>)
	[[nodiscard]] with<__dispatcher::unhandled_request_tag, F> on_unhandled_request (F &&callable) && noexcept
	{
		return with<__dispatcher::unhandled_request_tag, F>
		{
			std::in_place,
			std::move(std::get<H>(handlers_))...,
			std::forward<F>(callable)
		};
	}

	/// Return dispatcher that also calls \a callable with the message reader and the error for a message other than
	/// request that no on() callable handled: its message type is not registered or reading its content failed.
	/// Fails to compile if registered already, if \a callable is not callable as const with
	/// <tt>const message_reader\<Protocol\> &</tt> and <tt>const std::error_code &</tt>, or if constructing or
	/// moving \a callable may throw.
	template <typename F>
		requires requires(const std::decay_t<F> &f, const message_reader<Protocol> &r, const std::error_code e)
			{
				f(r, e);
			}
			&& __dispatcher::storable<F>
			&& (!__dispatcher::registered<__dispatcher::unhandled_other_tag, H...>)
	[[nodiscard]] with<__dispatcher::unhandled_other_tag, F> on_unhandled_other (F &&callable) && noexcept
	{
		return with<__dispatcher::unhandled_other_tag, F>
		{
			std::in_place,
			std::move(std::get<H>(handlers_))...,
			std::forward<F>(callable)
		};
	}

	/// Return result of callable registered with on() for message type of \a message, called with its content
	/// read as received<Protocol, Message>. Message type is compared against on() callables in registration order.
	///
	/// Calls catch-all instead, with the error:
	/// - errc::unexpected_message_type: no on() callable is registered for message type
	/// - errors of message_reader::read(): reading content fails
	///
	/// Catch-all is on_unhandled_request() callable for request, on_unhandled_other() callable for any other
	/// message.
	///
	/// Fails to compile if:
	/// - either catch-all is not registered
	/// - registered callables do not all return the same type
	/// - that type is an object type that is not move constructible
	///
	/// Non-throwing if:
	/// - every callable is non-throwing
	/// - result type is void, a reference, or nothrow move constructible
	[[nodiscard]] result_type dispatch (const message_reader<Protocol> &message) const noexcept(nothrow)
		requires __dispatcher::result<Protocol, H...>::valid
			&& __dispatcher::registered<__dispatcher::unhandled_request_tag, H...>
			&& __dispatcher::registered<__dispatcher::unhandled_other_tag, H...>
	{
		return dispatch(message, std::index_sequence_for<H...>{});
	}

private:

	std::tuple<H...> handlers_;

	template <size_t I>
	using handler_type = std::tuple_element_t<I, std::tuple<H...>>;

	template <typename... T>
	explicit message_dispatcher (std::in_place_t, T &&...handlers) noexcept
		: handlers_{std::forward<T>(handlers)...}
	{
	}

	template <size_t... I>
	result_type dispatch (
		const message_reader<Protocol> &message,
		std::index_sequence<I...>) const noexcept(nothrow)
	{
		const auto type = message.type();
		__dispatcher::result_slot<result_type> result;
		if ((dispatch_to<I>(message, type, result) || ...))
		{
			return result.take();
		}
		const auto error = make_error_code(errc::unexpected_message_type);
		if (__method::is_request<Protocol>(type))
		{
			return call_unhandled_request(message, error);
		}
		return call_unhandled_other(message, error);
	}

	template <size_t I>
	bool dispatch_to (
		const message_reader<Protocol> &message,
		uint16_t type,
		__dispatcher::result_slot<result_type> &result) const noexcept(nothrow)
	{
		if constexpr (handler_type<I>::key < 0)
		{
			return false;
		}
		else
		{
			if (handler_type<I>::key != type)
			{
				return false;
			}
			result.emplace([this, &message]() noexcept(nothrow)
			{
				return call<I>(message);
			});
			return true;
		}
	}

	template <size_t I>
	result_type call (const message_reader<Protocol> &message) const noexcept(nothrow)
	{
		using message_type = typename handler_type<I>::message_type;
		auto content = __message_content::empty<message_type>(__message_content::fields<message_type>{});
		if (const auto status = message.read_into(content); !status)
		{
			if constexpr (__method::is_request<Protocol>(__message_content::base_of<message_type>::type))
			{
				return call_unhandled_request(message, status.error());
			}
			else
			{
				return call_unhandled_other(message, status.error());
			}
		}
		return std::get<I>(handlers_).callable(received<Protocol, message_type>{message, content});
	}

	result_type call_unhandled_request (
		const message_reader<Protocol> &message,
		const std::error_code &error) const noexcept(nothrow)
	{
		constexpr auto index = __dispatcher::index_of<__dispatcher::unhandled_request_tag, H...>();
		return std::get<index>(handlers_).callable(unhandled_request<Protocol>{message}, error);
	}

	result_type call_unhandled_other (
		const message_reader<Protocol> &message,
		const std::error_code &error) const noexcept(nothrow)
	{
		constexpr auto index = __dispatcher::index_of<__dispatcher::unhandled_other_tag, H...>();
		return std::get<index>(handlers_).callable(message, error);
	}

	template <typename, typename...>
	friend class message_dispatcher;
};

} // namespace turner
