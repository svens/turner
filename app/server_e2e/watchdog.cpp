#include <app/server_e2e/watchdog.hpp>
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <utility>

namespace turner::app_server_e2e
{

watchdog::watchdog (callback on_expired)
	: on_expired_{std::move(on_expired)}
	, thread_{[this] { run(); }}
{
}

watchdog::~watchdog ()
{
	{
		const std::lock_guard lock{mutex_};
		stopped_ = true;
	}
	changed_.notify_one();
	thread_.join();
}

void watchdog::run ()
{
	std::unique_lock lock{mutex_};
	while (!stopped_)
	{
		const auto first = std::ranges::min_element(activities_, {}, &activity::deadline);
		if (first == activities_.end())
		{
			changed_.wait(lock);
		}
		else if (const auto deadline = first->deadline; clock::now() < deadline)
		{
			changed_.wait_until(lock, deadline);
		}
		else
		{
			first->on_expired();
			if (on_expired_)
			{
				on_expired_();
			}
			std::fflush(stdout);
			std::_Exit(EXIT_FAILURE);
		}
	}
}

watchdog::scope::scope (watchdog &owner, std::chrono::seconds timeout, callback on_expired)
	: owner{owner}
{
	{
		const std::lock_guard lock{owner.mutex_};
		entry = owner.activities_.insert(
			owner.activities_.end(),
			activity{.deadline = clock::now() + timeout, .on_expired = std::move(on_expired)}
		);
	}
	owner.changed_.notify_one();
}

watchdog::scope::~scope ()
{
	const std::lock_guard lock{owner.mutex_};
	owner.activities_.erase(entry);
}

} // namespace turner::app_server_e2e
