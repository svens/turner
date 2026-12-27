#pragma once

/**
 * \file turner/server/test.hpp
 * Helpers for tests of functions that take a received message
 * \internal
 */

#include <turner/test.hpp>
#include <turner/server/event.hpp>
#include <turner/dispatcher.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <span>
#include <system_error>
#include <utility>
#include <vector>

namespace turner_test::server
{

template <typename Protocol>
struct response
{
	std::vector<std::byte> bytes;

	template <typename Content>
	Content read () &
	{
		const auto message = parse<Protocol>(bytes);
		REQUIRE(message.type() == Content::type);
		const auto content = message.template read<Content>();
		REQUIRE(content);
		return *content;
	}
};

template <typename Protocol, typename Message, typename F>
response<Protocol> respond (const Message &content, F &&f)
{
	auto request = make_message<Protocol>(content, 256);
	const auto respond_into = [&](std::span<std::byte> target)
	{
		std::span<const std::byte> data;
		turner::message_dispatcher<Protocol>{}
			.template on<Message>([&](turner::received<Protocol, Message> message)
			{
				const turner::server::reply reply = f(std::move(message), target);
				data = reply.data;
			})
			.on_unhandled_request([](auto &&, const std::error_code &error)
			{
				FAIL("request not dispatched: " << error.message());
			})
			.on_unhandled_other([](auto &&, const std::error_code &error)
			{
				FAIL("message not dispatched: " << error.message());
			})
			.dispatch(parse<Protocol>(request))
		;
		CHECK(data.data() == target.data());
		return data;
	};

	const auto original = request;
	auto target = make_buffer(request.size());
	response<Protocol> separate{buffer_of(respond_into(target))};
	REQUIRE(hex(request) == hex(original));
	CHECK(hex(respond_into(request)) == hex(separate.bytes));
	return separate;
}

} // namespace turner_test::server
