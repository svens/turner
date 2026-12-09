#pragma once

/**
 * \file turner/bench.hpp
 * Benchmark helpers
 * \internal
 */

#include <turner/integrity.hpp>
#include <turner/reader.hpp>
#include <turner/test.hpp>
#include <pal/result.hpp>
#include <catch2/benchmark/catch_optimizer.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <span>
#include <vector>

namespace turner_bench
{

inline constexpr size_t payload_size = 1200;

inline constexpr auto sha1 = turner::integrity_algorithm::sha1;
inline constexpr auto sha256 = turner::integrity_algorithm::sha256;

inline std::vector<std::byte> owned (std::span<const std::byte> message)
{
	return {message.begin(), message.end()};
}

inline std::vector<std::byte> written (const pal::result<std::span<const std::byte>> &message)
{
	REQUIRE(message);
	return owned(*message);
}

template <typename Protocol, turner::integrity_algorithm Algorithm>
typename Protocol::integrity_key key ()
{
	if constexpr (Algorithm == sha1)
	{
		return turner_test::sha1_key<Protocol>();
	}
	else
	{
		return turner_test::sha256_key<Protocol>();
	}
}

template <typename Protocol>
turner::message_reader<Protocol> parse (std::vector<std::byte> &message)
{
	return Protocol::parse(message, message.size()).value();
}

template <typename... Content>
struct contents
{
	template <typename Protocol>
	static void read (const turner::message_reader<Protocol> &message) noexcept
	{
		(Catch::Benchmark::deoptimize_value(message.template read<Content>()), ...);
	}
};

} // namespace turner_bench
