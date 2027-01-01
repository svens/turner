#include <app/common/process.hpp>
#include <pal/version.hpp>
#include <algorithm>
#include <tuple>

#if !__pal_os_windows
	#include <sys/resource.h>
#endif

namespace turner::app_common::this_process
{

void raise_descriptor_limit (std::size_t count) noexcept
{
	#if __pal_os_windows
	{
		std::ignore = count;
	}
	#else
	{
		::rlimit limit{};
		if (::getrlimit(RLIMIT_NOFILE, &limit) == 0) // LCOV_EXCL_BR_LINE
		{
			limit.rlim_cur = std::clamp(::rlim_t{count}, limit.rlim_cur, limit.rlim_max);
			std::ignore = ::setrlimit(RLIMIT_NOFILE, &limit);
		}
	}
	#endif
}

} // namespace turner::app_common::this_process
