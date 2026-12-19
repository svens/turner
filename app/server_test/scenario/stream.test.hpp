#pragma once

/**
 * \file app/server_test/scenario/stream.test.hpp
 * Helpers of stream scenarios
 * \internal
 */

#include <turner/server/event.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <variant>

namespace turner::server_test
{

inline std::size_t need_more (const server::service_stream_data::result &result)
{
	const auto *size = std::get_if<server::service_stream_data::need_more>(&result.size);
	REQUIRE(size != nullptr);
	return size->total_size;
}

} // namespace turner::server_test
