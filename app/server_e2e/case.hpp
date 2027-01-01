#pragma once

/**
 * \file app/server_e2e/case.hpp
 * Test cases and what they run with
 */

#include <app/common/command_line.hpp>
#include <app/server_e2e/check.hpp>
#include <app/server_e2e/trace.hpp>
#include <pal/async/event_loop.hpp>
#include <pal/net/ip/tcp.hpp>
#include <pal/net/ip/udp.hpp>
#include <chrono>
#include <concepts>
#include <source_location>
#include <string_view>
#include <utility>

namespace turner::app_server_e2e
{

/// What a case runs with
struct context
{
	/// Server endpoint under test, or nullptr if the case starts its own servers
	const app_common::service_endpoint *server;

	/// True if the server is a child process of this one
	bool child_mode;

	/// Where to add events and messages
	app_server_e2e::trace &trace;

	/// Event loop of the calling thread
	pal::async::event_loop &loop;

	/// Time by which the case must be done
	pal::async::event_loop::clock::time_point deadline;

	/// Return copy of this context with \a endpoint as server
	[[nodiscard]] context with_server (const app_common::service_endpoint &endpoint) const
	{
		auto result = *this;
		result.server = &endpoint;
		return result;
	}

	/// Run the event loop until \a done returns true, and return true, or until \a until, and return false
	template <std::predicate F>
	[[nodiscard]] bool run_until (pal::async::event_loop::clock::time_point until, F done) const
	{
		using clock = pal::async::event_loop::clock;
		while (!done())
		{
			const auto now = clock::now();
			if (now >= until)
			{
				return false;
			}
			value_of(loop.run_for(until - now));
		}
		return true;
	}
};

/// Test case: a blocking function per transport it supports, or one that starts its own servers; nullptr for the others
struct test_case
{
	/// Name within its file: \c __func__ of the function that returns it
	std::string_view name;

	/// Case over UDP
	void (*udp) (const context &, pal::net::ip::udp) = nullptr;

	/// Case over TCP
	void (*tcp) (const context &, pal::net::ip::tcp) = nullptr;

	/// Case that starts turner-server itself; it runs in child mode only
	void (*process) (const context &) = nullptr;

	/// True if it checks behaviour only turner-server is known to have
	bool child_only = false;

	/// True if it may take many seconds: it gets longer timeouts and is left out of quick runs
	bool is_long = false;

	/// Where it is defined: path of the file below \c scenario/ is the first part of its full name
	std::source_location where = std::source_location::current();
};

/// Entry in the list of all cases, added by its constructor
class registered_case
{
public:

	/// Add case returned by \a make
	explicit registered_case (test_case (*make) ()) noexcept
		: make{make}
		, next{std::exchange(first, this)}
	{
	}

	registered_case (const registered_case &) = delete;
	registered_case &operator= (const registered_case &) = delete;

	/// Return the case
	test_case (*const make) ();

	/// Next entry, or nullptr
	const registered_case *const next;

	/// First entry, or nullptr. Order of entries is unspecified.
	static constinit const registered_case *first;
};

/// Adds case returned by \a Make to the list of all cases when instantiated explicitly:
/// \code
/// template struct add_case<example>;
/// \endcode
template <test_case (*Make) ()>
struct add_case
{
	/// Entry of the case
	static const registered_case entry;
};

template <test_case (*Make) ()>
const registered_case add_case<Make>::entry{Make};

} // namespace turner::app_server_e2e
