#pragma once

/**
 * \file turner/method.hpp
 * Protocol methods
 */

#include <concepts>
#include <cstdint>

namespace turner
{

/// Message class, encoded by protocol together with method number into message type
enum class message_class: uint8_t
{
	request, ///< Request
	indication, ///< Indication
	success, ///< Success response
	failure, ///< Error response
};

namespace __method
{

template <typename Protocol, uint16_t Number, typename Self, message_class Class>
struct message
{
	static_assert(std::same_as<typename Self::protocol_type, Protocol> && Self::method_number == Number);

	using protocol_type = Protocol;
	using method_type = Self;
	static constexpr uint16_t type = Protocol::message_type(Number, Class);
};

} // namespace __method

/**
 * Method \a Number of \a Protocol, base of \a Self. Each nested message struct of \a Self derives from its
 * <tt>*_type</tt> base, which carries \c protocol_type, \c method_type (\a Self) and \c type (message type number
 * from <tt>Protocol::message_type</tt>); a message class without nested struct has no message.
 */
template <typename Protocol, uint16_t Number, typename Self>
	requires (Number <= Protocol::max_method_number)
struct method
{
	/// Protocol of the method
	using protocol_type = Protocol;

	/// Method number
	static constexpr uint16_t method_number = Number;

	/// Base of nested \c request
	using request_type = __method::message<Protocol, Number, Self, message_class::request>;

	/// Base of nested \c success
	using success_type = __method::message<Protocol, Number, Self, message_class::success>;

	/// Base of nested \c failure
	using failure_type = __method::message<Protocol, Number, Self, message_class::failure>;

	/// Base of nested \c indication
	using indication_type = __method::message<Protocol, Number, Self, message_class::indication>;

private:

	method () = default;
	friend Self;
};

} // namespace turner
