#pragma once

/**
 * \file app/server_e2e/trace.hpp
 * What happened during a case
 */

#include <chrono>
#include <cstddef>
#include <mutex>
#include <span>
#include <string>
#include <string_view>

namespace turner::app_server_e2e
{

/// Events and messages of a case with the time since its start, or nothing if disabled. Its functions are callable from
/// any thread.
class trace
{
public:

	/// Construct trace that ignores everything unless \a enabled
	explicit trace (bool enabled) noexcept
		: enabled_{enabled}
	{
	}

	/// Return true if it is enabled
	[[nodiscard]] bool is_enabled () const noexcept
	{
		return enabled_;
	}

	/// Add event \a what
	void event (std::string_view what);

	/// Add sent message \a bytes
	void sent (std::span<const std::byte> bytes);

	/// Add received message \a bytes
	void received (std::span<const std::byte> bytes);

	/// Return everything added, each line starting with a line end
	[[nodiscard]] std::string text () const
	{
		const std::lock_guard lock{mutex_};
		return text_;
	}

private:

	const bool enabled_;
	std::chrono::steady_clock::time_point start_ = std::chrono::steady_clock::now();
	mutable std::mutex mutex_{};
	std::string text_{};

	void message (char direction, std::span<const std::byte> bytes);
};

} // namespace turner::app_server_e2e
