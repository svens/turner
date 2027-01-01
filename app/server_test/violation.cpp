#include <app/server_test/violation.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/internal/catch_test_failure_exception.hpp>
#include <string_view>

namespace turner::app_server_test
{

void violation_handler (std::string_view what)
{
	FAIL_CHECK(what);
	Catch::throw_test_failure_exception();
}

} // namespace turner::app_server_test
