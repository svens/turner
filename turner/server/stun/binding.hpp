#pragma once

/**
 * \file turner/server/stun/binding.hpp
 * STUN Binding
 */

#include <turner/server/dispatch.hpp>
#include <turner/server/event.hpp>
#include <turner/server/input_context.hpp>
#include <turner/dispatcher.hpp>
#include <turner/stun.hpp>
#include <turner/turn.hpp>
#include <turner/value.hpp>
#include <utility>

namespace turner::server
{

/// Return content of response to Binding request from \a remote
[[nodiscard]] stun::binding::success make_binding_success (const transport_address &remote) noexcept;

/// Handle Binding \a request
template <typename Host, typename StaticConfig>
[[nodiscard]] reply on_binding (
	const input_context<Host, StaticConfig> &context,
	received<turn, stun::binding::request> &&request) noexcept
{
	const auto written = respond(context, std::move(request), make_binding_success(context.remote)).finish();
	return {.data = *written};
}

/// Handle Binding indication, a keepalive: nothing to answer
template <typename Host, typename StaticConfig>
[[nodiscard]] ignore on_binding_indication (
	const input_context<Host, StaticConfig> &,
	received<turn, stun::binding::indication> &&) noexcept
{
	return {};
}

} // namespace turner::server
