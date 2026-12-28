#pragma once

/**
 * \file turner/server/host.hpp
 * Hooks and observations the server calls on its host
 */

#include <turner/server/observe.hpp>
#include <turner/stun.hpp>
#include <concepts>
#include <type_traits>

namespace turner::server
{

/// \a T observes \a Event
template <typename T, typename Event>
concept observes = requires (T &observer, const Event &event)
{
	{ observer.observe(event) } noexcept -> std::same_as<void>;
};

/// Host of the server: provides the hooks the server calls and \c observe() for every observation;
/// <tt>void observe (const auto &) noexcept</tt> covers those it does not use.
template <typename T>
concept host = std::is_class_v<T>
	&& observes<T, request<stun::binding::request>>
	&& observes<T, response<stun::binding::success>>
	&& observes<T, response<stun::binding::failure>>;

} // namespace turner::server
