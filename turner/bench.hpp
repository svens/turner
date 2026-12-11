#pragma once

/**
 * \file turner/bench.hpp
 * Benchmark helpers
 * \internal
 */

#include <turner/error.hpp>
#include <turner/integrity.hpp>
#include <turner/method.hpp>
#include <turner/reader.hpp>
#include <turner/test.hpp>
#include <turner/writer.hpp>
#include <pal/result.hpp>
#include <catch2/benchmark/catch_optimizer.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <span>
#include <system_error>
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

enum class tag
{
	binding,
	binding_indication,
	binding_success,
	allocate,
	refresh,
	create_permission,
	channel_bind,
	send_indication,
	send_request,
	set_active_destination,
	data_indication,
	unregistered_request,
	failed_request,
	unregistered_other,
	failed_other,
};

template <typename Content>
tag handled (const Content &content, tag result) noexcept
{
	Catch::Benchmark::deoptimize_value(&content);
	return result;
}

inline tag unhandled (std::error_code error, tag unregistered, tag failed) noexcept
{
	Catch::Benchmark::deoptimize_value(error.value());
	return error == turner::errc::unexpected_message_type ? unregistered : failed;
}

template <tag Tag>
inline constexpr auto handler = [](auto message) noexcept
{
	return handled(*message, Tag);
};

inline constexpr auto unhandled_request_handler = [](auto, std::error_code error) noexcept
{
	return unhandled(error, tag::unregistered_request, tag::failed_request);
};

inline constexpr auto unhandled_other_handler = [](const auto &, std::error_code error) noexcept
{
	return unhandled(error, tag::unregistered_other, tag::failed_other);
};

template <typename Content, typename Protocol, typename F>
tag read_and_call (const turner::message_reader<Protocol> &message, F callable) noexcept
{
	const auto content = message.template read<Content>();
	if (!content)
	{
		if constexpr (turner::__method::is_request<Protocol>(Content::type))
		{
			return unhandled_request_handler(message, content.error());
		}
		else
		{
			return unhandled_other_handler(message, content.error());
		}
	}
	return callable(&*content);
}

template <typename Protocol>
tag unregistered (const turner::message_reader<Protocol> &message) noexcept
{
	const auto error = make_error_code(turner::errc::unexpected_message_type);
	if (turner::__method::is_request<Protocol>(message.type()))
	{
		return unhandled_request_handler(message, error);
	}
	return unhandled_other_handler(message, error);
}

template <typename Protocol, typename Message>
std::vector<std::byte> message_of (const typename Protocol::transaction_id &id, const Message &message)
{
	auto buffer = turner_test::make_buffer(2048);
	return turner_bench::written(turner::message_writer<Protocol>{buffer, id, message}.finish());
}

} // namespace turner_bench
