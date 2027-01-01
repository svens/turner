#include <app/common/process.hpp>
#include <pal/version.hpp>

#if !__pal_os_windows

#include <catch2/catch_test_macros.hpp>
#include <algorithm>
#include <sys/resource.h>

namespace
{

using namespace turner::app_common::this_process;

::rlimit descriptor_limit ()
{
	::rlimit limit{};
	REQUIRE(::getrlimit(RLIMIT_NOFILE, &limit) == 0);
	return limit;
}

TEST_CASE("app_common/process")
{
	const auto before = descriptor_limit();

	SECTION("raise_descriptor_limit: lower than current")
	{
		raise_descriptor_limit(1);
		CHECK(descriptor_limit().rlim_cur == before.rlim_cur);
	}

	SECTION("raise_descriptor_limit: higher than current")
	{
		::rlimit lowered = before;
		lowered.rlim_cur = (std::min)(before.rlim_cur, ::rlim_t{128});
		REQUIRE(::setrlimit(RLIMIT_NOFILE, &lowered) == 0);

		raise_descriptor_limit(256);
		CHECK(descriptor_limit().rlim_cur == (std::min)(before.rlim_max, ::rlim_t{256}));
		REQUIRE(::setrlimit(RLIMIT_NOFILE, &before) == 0);
	}

	CHECK(descriptor_limit().rlim_max == before.rlim_max);
}

} // namespace

#endif // !__pal_os_windows
