#pragma once

/**
 * \file turner/server/protocol_handler.hpp
 * Shape of protocol handlers the server forwards inputs to
 */

#include <turner/server/event.hpp>
#include <concepts>

namespace turner::server
{

/// Handler of one protocol's inputs, each at time of type \a TimePoint
template <typename T, typename TimePoint>
concept protocol_handler = requires (
	T &handler,
	const TimePoint &now,
	const service_datagram &datagram,
	const service_stream_data &stream_data)
{
	{ handler.on_datagram(now, datagram) } noexcept -> std::same_as<service_datagram::result>;
	{ handler.on_stream_data(now, stream_data) } noexcept -> std::same_as<service_stream_data::result>;
};

} // namespace turner::server
