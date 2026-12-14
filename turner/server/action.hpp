#pragma once

/**
 * \file turner/server/action.hpp
 * Actions the host takes after an input
 *
 * Bytes of an action refer to a buffer passed to the input and stay valid until the host reuses that buffer.
 */

#include <cstddef>
#include <span>

namespace turner::server
{

/// Ignore the input's bytes; send nothing
struct ignore
{
};

/// Send \a data back to the sender of the input
struct reply
{
	/// Bytes to send
	std::span<const std::byte> data;
};

} // namespace turner::server
