#pragma once

/**
 * \file app/server_test/violation.hpp
 * Invariant violation reporting
 */

#include <format>
#include <string_view>
#include <utility>

namespace turner::app_server_test
{

/// Report broken invariant \a what. Each executable linking the fakes defines it; it does not return.
[[noreturn]] void violation_handler (std::string_view what);

/// Report broken invariant described by \a format and \a args
template <typename... Args>
[[noreturn]] void violation (std::format_string<Args...> format, Args &&...args)
{
	violation_handler(std::format(format, std::forward<Args>(args)...));
}

} // namespace turner::app_server_test
