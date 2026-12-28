#pragma once

/**
 * \file turner/server/observe.hpp
 * Observations the server passes to \c observe() of its host, for monitoring and logging
 *
 * \c observe() does not block and does not call back into the server. References are valid until it returns.
 */

#include <turner/server/id.hpp>

namespace turner::server
{

/// Request received. Request with unhandled method or unreadable content is not observed.
template <typename Message>
struct request
{
	/// Content of the request
	const Message &message;

	/// Transaction ID of the request
	const typename Message::protocol_type::transaction_id &transaction_id;

	/// Client channel of the request's session, or default id if it has none
	client_channel_id channel;
};

/// Response to the server::request of the same input. A dropped request has none. Attributes sent in addition to
/// \a Message, such as the list of unknown attributes with error 420, are not observed.
template <typename Message>
struct response
{
	/// Content of the response
	const Message &message;

	/// Transaction ID of the request and the response
	const typename Message::protocol_type::transaction_id &transaction_id;

	/// Client channel of the request's session, or default id if it has none
	client_channel_id channel;
};

} // namespace turner::server
