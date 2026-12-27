#pragma once

/**
 * \file turner/server/stun/binding.hpp
 * STUN Binding
 */

#include <turner/server/event.hpp>
#include <turner/server/input_context.hpp>
#include <turner/dispatcher.hpp>
#include <turner/stun.hpp>
#include <turner/turn.hpp>
#include <turner/value.hpp>
#include <cstddef>
#include <span>
#include <utility>

namespace turner::server
{

/// Turn \a request from \a remote into its response, written into \a response
[[nodiscard]] reply make_binding_response (
	received<turn, stun::binding::request> &&request,
	const transport_address &remote,
	std::span<std::byte> response
) noexcept;

/// Handle Binding \a request
template <typename Host, typename StaticConfig>
[[nodiscard]] reply on_binding (
	const input_context<Host, StaticConfig> &context,
	received<turn, stun::binding::request> &&request) noexcept
{
	return make_binding_response(std::move(request), context.remote, context.response);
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
