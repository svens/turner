#pragma once

/**
 * \file turner/server/id.hpp
 * Ids of server entities shared with the host
 */

#include <cstdint>

namespace turner::server
{

namespace __id
{

struct access;

} // namespace __id

/// Id of a server entity of the kind \a Tag: a dense index and a generation.
///
/// Only the server issues ids. Indices are dense below the kind's maximum, so the host can use \c index() as an array
/// index. A reused index carries a new generation, so comparing ids tells an entity from its successor in the same
/// slot. A default-constructed id is never issued and matches no live entity.
template <typename Tag>
class basic_id
{
public:

	constexpr basic_id () noexcept = default;

	/// Return dense index of this id
	[[nodiscard]] constexpr uint16_t index () const noexcept
	{
		return index_;
	}

	/// Return true if \a a and \a b name the same entity
	friend constexpr bool operator== (basic_id a, basic_id b) noexcept = default;

private:

	uint16_t index_{};
	uint16_t generation_{};

	friend struct __id::access;
};

/// Id of a client channel: a stream, or the 5-tuple of a datagram session
using client_channel_id = basic_id<struct client_channel_tag>;

/// Id of a peer channel: one peer endpoint through one allocation
using peer_channel_id = basic_id<struct peer_channel_tag>;

/// Id of an allocation: its dedicated sockets or the multiplexed listener it uses
using allocation_id = basic_id<struct allocation_tag>;

} // namespace turner::server
