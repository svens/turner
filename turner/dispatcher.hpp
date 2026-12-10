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
#include <system_error>
#include <tuple>
#include <type_traits>
#include <utility>

namespace turner
{

template <typename Protocol, typename... H>
class message_dispatcher;

/**
 * \a Message read from validated \a Protocol message, with the message reader. Move-only.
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

	/// Not available: move-only
	received (const received &) = delete;

	/// Not available: move-only
	received &operator= (const received &) = delete;

	/// Move-construct
	received (received &&) noexcept = default;

	/// Move-assign
	received &operator= (received &&) noexcept = default;

	/// Return content, for member access
	[[nodiscard]] const Message *operator-> () const noexcept
	{
		return &content_;
	}

	/// Return content
	[[nodiscard]] const Message &operator* () const noexcept
	{
		return content_;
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
			&& std::same_as<__message_content::base_of<Message>, typename Method::request_type>
			&& message_content<typename Method::success>
			&& __message_content::usable<typename Method::success, Protocol>
			&& std::same_as<
				__message_content::base_of<typename Method::success>,
				typename Method::success_type
			>
	[[nodiscard]] message_writer<Protocol> to_success (const typename Method::success &content) && noexcept
	{
		return std::move(reader_).to_response(content);
	}

	/// Turn request into writer of its \c method_type failure response with attributes of \a content written, as
	/// message_reader::to_response(); its preconditions apply. Received and everything read from it are invalid
	/// after the call.
	template <typename Method = method_type>
		requires std::same_as<Method, method_type>
			&& std::same_as<__message_content::base_of<Message>, typename Method::request_type>
			&& message_content<typename Method::failure>
			&& __message_content::usable<typename Method::failure, Protocol>
			&& std::same_as<
				__message_content::base_of<typename Method::failure>,
				typename Method::failure_type
			>
	[[nodiscard]] message_writer<Protocol> to_failure (const typename Method::failure &content) && noexcept
	{
		return std::move(reader_).to_response(content);
	}

private:

	message_reader<Protocol> reader_;
	Message content_;

	explicit received (message_reader<Protocol> reader) noexcept
		: reader_{reader}
		, content_{__message_content::empty<Message>(__message_content::fields<Message>{})}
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

	/// Not available: move-only
	unhandled_request (const unhandled_request &) = delete;

	/// Not available: move-only
	unhandled_request &operator= (const unhandled_request &) = delete;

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

private:

	message_reader<Protocol> reader_;

	explicit unhandled_request (message_reader<Protocol> reader) noexcept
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

template <typename Protocol, typename H>
struct invocation;

template <typename Protocol, typename Message, typename F>
struct invocation<Protocol, handler<Message, F>>
{
	using result_type = std::invoke_result_t<const F &, received<Protocol, Message>>;
	static constexpr bool nothrow = std::is_nothrow_invocable_v<const F &, received<Protocol, Message>>;
};

template <typename Protocol, typename F>
struct invocation<Protocol, handler<unhandled_request_tag, F>>
{
	using result_type = std::invoke_result_t<const F &, unhandled_request<Protocol>, const std::error_code &>;
	static constexpr bool nothrow = std::is_nothrow_invocable_v<
		const F &,
		unhandled_request<Protocol>,
		const std::error_code &
	>;
};

template <typename Protocol, typename F>
struct invocation<Protocol, handler<unhandled_other_tag, F>>
{
	using result_type = std::invoke_result_t<
		const F &,
		const message_reader<Protocol> &,
		const std::error_code &
	>;
	static constexpr bool nothrow = std::is_nothrow_invocable_v<
		const F &,
		const message_reader<Protocol> &,
		const std::error_code &
	>;
};

template <typename Protocol, typename... H>
struct result
{
};

template <typename Protocol, typename First, typename... H>
	requires (std::same_as<
		typename invocation<Protocol, First>::result_type,
		typename invocation<Protocol, H>::result_type
	> && ...)
struct result<Protocol, First, H...>
{
	using type = typename invocation<Protocol, First>::result_type;
};

template <typename Protocol, typename... H>
struct result_or_void
{
	using type = void;
};

template <typename Protocol, typename... H>
	requires requires
	{
		typename result<Protocol, H...>::type;
	}
struct result_or_void<Protocol, H...>
{
	using type = typename result<Protocol, H...>::type;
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

	using result_type = typename __dispatcher::result_or_void<Protocol, H...>::type;

	static constexpr bool nothrow = (__dispatcher::invocation<Protocol, H>::nothrow && ...);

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
		return with<Message, F>{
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
		return with<__dispatcher::unhandled_request_tag, F>{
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
		return with<__dispatcher::unhandled_other_tag, F>{
			std::in_place,
			std::move(std::get<H>(handlers_))...,
			std::forward<F>(callable)
		};
	}

	/// Return result of callable registered with on() for message type of \a message, called with its content
	/// read as received<Protocol, Message>.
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
	///
	/// Non-throwing if every callable is.
	[[nodiscard]] result_type dispatch (message_reader<Protocol> message) const noexcept(nothrow)
		requires requires
			{
				typename __dispatcher::result<Protocol, H...>::type;
			}
			&& __dispatcher::registered<__dispatcher::unhandled_request_tag, H...>
			&& __dispatcher::registered<__dispatcher::unhandled_other_tag, H...>
	{
		return dispatch_from<0>(message, message.type());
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

	template <size_t I>
	result_type dispatch_from (const message_reader<Protocol> &message, uint16_t type) const noexcept(nothrow)
	{
		if constexpr (I == sizeof...(H))
		{
			const auto error = make_error_code(errc::unexpected_message_type);
			if (__method::is_request<Protocol>(type))
			{
				return call_unhandled_request(message, error);
			}
			return call_unhandled_other(message, error);
		}
		else if constexpr (handler_type<I>::key < 0)
		{
			return dispatch_from<I + 1>(message, type);
		}
		else
		{
			if (handler_type<I>::key == type)
			{
				return call<I>(message);
			}
			return dispatch_from<I + 1>(message, type);
		}
	}

	template <size_t I>
	result_type call (const message_reader<Protocol> &message) const noexcept(nothrow)
	{
		using message_type = typename handler_type<I>::message_type;
		received<Protocol, message_type> read{message};
		if (const auto status = read.reader_.read_into(read.content_); !status)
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
		return std::get<I>(handlers_).callable(std::move(read));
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
