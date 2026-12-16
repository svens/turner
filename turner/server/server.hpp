#pragma once

/**
 * \file turner/server/server.hpp
 * TURN server
 */

#include <turner/server/event.hpp>
#include <turner/server/id.hpp>
#include <turner/server/static_config.hpp>
#include <tuple>

namespace turner::server
{

/// Server state machine without I/O
/// \tparam Host Pushes inputs
/// \tparam StaticConfig Compile-time configuration
template <typename Host, typename StaticConfig = static_config>
class server
{
	static_assert(__static_config::clock<typename StaticConfig::clock_type>);

public:

	/// Time point of StaticConfig::clock_type
	using time_point = typename StaticConfig::clock_type::time_point;

	/// Duration of StaticConfig::clock_type
	using duration = typename StaticConfig::clock_type::duration;

	/// Construct server calling hooks of \a host
	explicit server (Host &host) noexcept
		: host_{host}
	{
	}

	/// Handle \a input received on a service socket at \a now
	[[nodiscard]] service_datagram::action on_service_datagram (
		const time_point &now,
		const service_datagram &input) noexcept
	{
		std::ignore = now;
		std::ignore = input;
		return ignore{};
	}

private:

	Host &host_;
};

} // namespace turner::server
