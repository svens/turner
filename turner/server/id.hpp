#pragma once

/**
 * \file turner/server/id.hpp
 * Ids of server entities shared with the host
 */

#include <cstdint>

namespace turner::server
{

/// Id of a server entity of the kind \a Tag: a dense index and a generation.
///
/// The server issues ids. Indices are dense below the kind's maximum, so the host can use \c index() as an array
/// index. A reused index carries a new generation, so comparing ids tells an entity from its successor in the same
/// slot. A default-constructed id is never issued and matches no live entity.
template <typename Tag>
class basic_id
{
public:

	/// Index and generation of an id
	struct fields
	{
		/// Dense index
		uint16_t index;

		/// Generation of the index
		uint16_t generation;

		/// Return true if \a a and \a b are equal
		friend constexpr bool operator== (fields a, fields b) noexcept = default;
	};

	constexpr basic_id () noexcept = default;

	/// Construct id from \a fields
	constexpr explicit basic_id (fields fields) noexcept
		: fields_{fields}
	{
	}

	/// Return dense index of this id
	[[nodiscard]] constexpr uint16_t index () const noexcept
	{
		return fields_.index;
	}

	/// Return true if \a a and \a b name the same entity
	friend constexpr bool operator== (basic_id a, basic_id b) noexcept = default;

private:

	fields fields_{};
};

/// Id of a client channel: a stream, or the 5-tuple of a datagram session
using client_channel_id = basic_id<struct client_channel_tag>;

/// Id of a peer channel: one peer endpoint through one allocation
using peer_channel_id = basic_id<struct peer_channel_tag>;

/// Id of an allocation: its dedicated sockets or the multiplexed service socket it uses
using allocation_id = basic_id<struct allocation_tag>;

} // namespace turner::server
