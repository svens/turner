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

namespace __dispatcher
{

struct access
{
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

} // namespace __dispatcher

} // namespace turner
