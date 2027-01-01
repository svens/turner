#pragma once

/**
 * \file app/server_e2e/check.hpp
 * Checks of a case: a failed one throws and ends the case
 */

#include <turner/value.hpp>
#include <pal/net/ip/udp.hpp>
#include <pal/result.hpp>
#include <concepts>
#include <format>
#include <source_location>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <type_traits>
#include <utility>

namespace turner::app_server_e2e
{

/// Failed check
class failure: public std::runtime_error
{
public:

	/// Construct failure \a what at \a where
	explicit failure (
		std::string_view what,
		const std::source_location &where = std::source_location::current())
		: std::runtime_error{std::format("{}:{}: {}", where.file_name(), where.line(), what)}
	{
	}
};

/// Return \a value as text
inline std::string to_text (const transport_address &value)
{
	return std::format("{}", pal::net::ip::udp::endpoint{value.address, value.port});
}

/// Return \a error as text
inline std::string to_text (const std::error_code &error)
{
	return std::format("{} ({}:{})", error.message(), error.category().name(), error.value());
}

/// Fail with \a what unless \a condition is true
inline void check (
	bool condition,
	std::string_view what,
	const std::source_location &where = std::source_location::current())
{
	if (!condition)
	{
		throw failure{what, where};
	}
}

/// Fail unless \a actual equals \a expected
template <std::equality_comparable T>
void check_equal (
	const T &actual,
	const std::type_identity_t<T> &expected,
	const std::source_location &where = std::source_location::current())
{
	if (!(actual == expected))
	{
		throw failure{std::format("got {}, expected {}", to_text(actual), to_text(expected)), where};
	}
}

/// Return value of \a result, or fail with its error
template <typename T>
T value_of (pal::result<T> &&result, const std::source_location &where = std::source_location::current())
{
	if (!result)
	{
		throw failure{to_text(result.error()), where};
	}
	if constexpr (!std::is_void_v<T>)
	{
		return std::move(*result);
	}
}

/// Fail unless \a result holds \a error
template <typename T, typename Error>
void check_error (
	const pal::result<T> &result,
	Error error,
	const std::source_location &where = std::source_location::current())
{
	const auto expected = to_text(make_error_code(error));
	if (result)
	{
		throw failure{std::format("got success, expected {}", expected), where};
	}
	if (result.error() != error)
	{
		throw failure{std::format("got {}, expected {}", to_text(result.error()), expected), where};
	}
}

} // namespace turner::app_server_e2e
