#pragma once

/**
 * \file turner/dispatcher.hpp
 * Message dispatcher
 */

#include <turner/method.hpp>
#include <turner/reader.hpp>
#include <turner/writer.hpp>
#include <pal/result.hpp>
#include <concepts>
#include <expected>
#include <system_error>
#include <tuple>
#include <type_traits>
#include <utility>

namespace turner
{

namespace __dispatcher
{

struct access;

} // namespace __dispatcher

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

	friend struct __dispatcher::access;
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

	friend struct __dispatcher::access;
};

namespace __dispatcher
{

struct access
{
	template <typename Protocol>
	[[nodiscard]] static unhandled_request<Protocol> unhandled (message_reader<Protocol> reader) noexcept
	{
		return unhandled_request<Protocol>{reader};
	}

	template <typename Message, typename Protocol>
	[[nodiscard]] static pal::result<received<Protocol, Message>> read (message_reader<Protocol> reader) noexcept
	{
		using result_type = pal::result<received<Protocol, Message>>;
		auto result = std::expected<void, typename result_type::error_type>{}.transform([reader]() noexcept
		{
			return received<Protocol, Message>{reader};
		});
		if (const auto status = result->reader_.read_into(result->content_); !status)
		{
			result = pal::unexpected{status.error()};
		}
		return result;
	}
};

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
	static constexpr int key = __dispatcher::key<Message>;

	F callable;
};

template <typename Message, typename... H>
constexpr bool registered = ((H::key == key<Message>) || ...);

template <typename F>
concept storable = std::is_nothrow_constructible_v<std::decay_t<F>, F>
	&& std::is_nothrow_move_constructible_v<std::decay_t<F>>;

} // namespace __dispatcher

/**
 * Builder of message dispatch for \a Protocol: start with an empty <tt>message_dispatcher\<Protocol\>{}</tt>,
 * register a callable per message with on(), and catch-all callables with on_unhandled_request() and
 * on_unhandled_other(). \a H are the registered callables, added by these functions only.
 */
template <typename Protocol, typename... H>
class message_dispatcher
{
	template <typename Message, typename F>
	using with = message_dispatcher<Protocol, H..., __dispatcher::handler<Message, std::decay_t<F>>>;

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
	/// \c std::error_code, or if constructing or moving \a callable may throw.
	template <typename F>
		requires requires(const std::decay_t<F> &f, unhandled_request<Protocol> r, std::error_code error)
			{
				f(std::move(r), error);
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
	/// <tt>const message_reader\<Protocol\> &</tt> and \c std::error_code, or if constructing or moving
	/// \a callable may throw.
	template <typename F>
		requires requires(const std::decay_t<F> &f, const message_reader<Protocol> &r, std::error_code error)
			{
				f(r, error);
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

private:

	std::tuple<H...> handlers_;

	template <typename... T>
	explicit message_dispatcher (std::in_place_t, T &&...handlers) noexcept
		: handlers_{std::forward<T>(handlers)...}
	{
	}

	template <typename, typename...>
	friend class message_dispatcher;
};

} // namespace turner
