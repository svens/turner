#include <app/server_test/violation.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/internal/catch_test_failure_exception.hpp>
#include <string_view>

namespace turner::server_test
{

void violation_handler (std::string_view what)
{
	FAIL_CHECK(what);
	Catch::throw_test_failure_exception();
}

} // namespace turner::server_test
