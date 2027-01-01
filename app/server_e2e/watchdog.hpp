#pragma once

/**
 * \file app/server_e2e/watchdog.hpp
 * Time limit for blocking activities
 */

#include <chrono>
#include <condition_variable>
#include <functional>
#include <list>
#include <mutex>
#include <thread>
#include <utility>

namespace turner::app_server_e2e
{

/// Ends this process if an activity takes too long
class watchdog
{
public:

	/// Called on another thread before this process ends
	using callback = std::function<void()>;

	/// Construct with optional \a on_expired, called after the one of the activity
	explicit watchdog (callback on_expired = {});

	~watchdog ();

	watchdog (const watchdog &) = delete;
	watchdog &operator= (const watchdog &) = delete;

	/// Run \a f, which may take at most \a timeout. \a on_expired is called while \a f is still running.
	template <typename F>
	decltype(auto) guard (std::chrono::seconds timeout, F f, callback on_expired)
	{
		const scope scope{*this, timeout, std::move(on_expired)};
		return f();
	}

private:

	using clock = std::chrono::steady_clock;

	struct activity
	{
		clock::time_point deadline;
		callback on_expired;
	};

	struct scope
	{
		watchdog &owner;
		std::list<activity>::iterator entry;

		scope (watchdog &owner, std::chrono::seconds timeout, callback on_expired);
		~scope ();

		scope (const scope &) = delete;
		scope &operator= (const scope &) = delete;
	};

	const callback on_expired_;
	std::mutex mutex_{};
	std::condition_variable changed_{};
	std::list<activity> activities_{};
	bool stopped_ = false;
	std::thread thread_;

	void run ();
};

} // namespace turner::app_server_e2e
