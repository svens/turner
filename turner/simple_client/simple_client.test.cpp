#include <turner/test.hpp>
#include <turner/simple_client/stun.test.hpp>
#include <turner/simple_client/simple_client.hpp>
#include <turner/error.hpp>
#include <turner/field.hpp>
#include <turner/protocol_error.hpp>
#include <turner/stun.hpp>
#include <turner/writer.hpp>
#include <catch2/catch_template_test_macros.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <span>
#include <system_error>
#include <vector>

namespace
{

using turner::errc;
using turner::protocol_errc;
using turner::stun;
using turner::simple_client::simple_client;
using turner_test::append;
using turner_test::buffer_of;
using turner_test::bytes;
using turner_test::failed;
using turner_test::hex;
using turner_test::make_buffer;
using turner_test::peer_address;
using turner_test::server_address;
using turner_test::stun_id;
using turner_test::simple_client::stun_binding;

template <typename Protocol, typename Message>
concept can_make = requires(
	const simple_client<Protocol> &client,
	const typename Protocol::transaction_id &id,
	std::span<std::byte> buffer,
	const Message &message)
{
	client.make(id, buffer, message);
};

template <typename Protocol, typename Message>
concept can_expect = requires(
	const simple_client<Protocol> &client,
	const typename Protocol::transaction_id &id,
	std::span<std::byte> received)
{
	client.template expect<Message>(id, received);
};

template <typename Method>
concept has_request = requires { typename Method::request; };

template <typename Method>
concept has_indication = requires { typename Method::indication; };

template <typename Method>
concept has_success = requires { typename Method::success; };

static_assert(!can_make<stun, stun::credentials>);
static_assert(!can_expect<stun, stun::challenge>);

template <typename Fixture, typename Content>
std::vector<std::byte> message_of (const Content &content)
{
	auto buffer = make_buffer();
	const auto message = turner::message_writer<typename Fixture::protocol_type>{
		buffer,
		Fixture::transaction_id,
		content
	}.finish();
	REQUIRE(message);
	return buffer_of(*message);
}

TEMPLATE_TEST_CASE("simple_client", "", stun_binding)
{
	using Protocol = typename TestType::protocol_type;
	using method = typename TestType::method;

	constexpr auto &id = TestType::transaction_id;
	const simple_client<Protocol> client;

	const auto check_make = [&](const auto &content, std::span<const std::byte> expected)
	{
		auto buffer = make_buffer();
		CHECK(hex(client.make(id, buffer, content)) == hex(expected));

		const auto small = std::span{buffer}.first(expected.size() - 1);
		CHECK(client.make(id, small, content) == failed(errc::buffer_too_small));
	};

	if constexpr (has_request<method>)
	{
		using request = typename method::request;
		static_assert(can_make<Protocol, request>);
		static_assert(!can_expect<Protocol, request>);

		SECTION("make: request")
		{
			check_make(TestType::request(), TestType::request_bytes);
		}
	}

	if constexpr (has_indication<method>)
	{
		using indication = typename method::indication;
		static_assert(can_make<Protocol, indication>);
		static_assert(!can_expect<Protocol, indication>);

		SECTION("make: indication")
		{
			check_make(TestType::indication(), TestType::indication_bytes);
		}
	}

	if constexpr (has_success<method>)
	{
		using success = typename method::success;
		static_assert(can_expect<Protocol, success>);
		static_assert(!can_make<Protocol, success>);
		static_assert(!can_make<Protocol, typename method::failure>);
		static_assert(!can_expect<Protocol, typename method::failure>);

		const auto check_success = [&](std::vector<std::byte> received)
		{
			const auto response = client.template expect<success>(id, received);
			REQUIRE(response);
			CHECK(hex(message_of<TestType>(*response)) == hex(message_of<TestType>(TestType::success())));
		};

		const auto check_error = [&](std::vector<std::byte> received, std::error_code expected)
		{
			const auto response = client.template expect<success>(id, received);
			REQUIRE_FALSE(response);
			CHECK(response.error() == expected);
		};

		auto received = message_of<TestType>(TestType::success());

		SECTION("expect: success")
		{
			check_success(received);
		}

		SECTION("expect: unknown comprehension-optional attribute")
		{
			append<Protocol>(received, 0xff31, "");
			check_success(received);
		}

		SECTION("expect: unknown comprehension-required attribute")
		{
			append<Protocol>(received, 0x7f31, "");
			check_error(received, errc::unknown_attribute);
		}

		SECTION("expect: incomplete")
		{
			received.pop_back();
			check_error(received, errc::incomplete);
		}

		SECTION("expect: bytes after message")
		{
			received.push_back(turner_test::garbage);
			check_error(received, errc::unexpected_message_length);
		}

		SECTION("expect: another transaction")
		{
			received[Protocol::header_size - 1] ^= std::byte{1};
			check_error(received, errc::transaction_id_mismatch);
		}

		SECTION("expect: not a response")
		{
			check_error(buffer_of(TestType::request_bytes), errc::unexpected_message_type);
		}

		SECTION("expect: failure")
		{
			const typename method::failure content{.error_code = protocol_errc::unauthorized};
			check_error(message_of<TestType>(content), protocol_errc::unauthorized);
		}

		SECTION("expect: failure without ERROR-CODE")
		{
			struct failure_without_error_code: method::failure_type
			{
			};
			check_error(message_of<TestType>(failure_without_error_code{}), errc::attribute_not_found);
		}
	}
}

TEST_CASE("simple_client/protocol specific")
{
	const simple_client<stun> client;

	SECTION("stun: application message")
	{
		struct custom_request: stun::binding::request_type
		{
			turner::optional<stun::software> software{};
		};

		auto buffer = make_buffer();
		const auto request = client.make(stun_id, buffer, custom_request{.software = "test"});
		CHECK(hex(request) == "000100082112a4420102030405060708090a0b0c8022000474657374");
	}

	SECTION("stun: binding success with MAPPED-ADDRESS")
	{
		auto received = buffer_of(bytes(
			"01010018" "2112a442" "01020304" "05060708" "090a0b0c"
			"00010008" "00010d96" "c0000201"
			"00200008" "0001a147" "e112a643"
		));
		const auto response = client.expect<stun::binding::success>(stun_id, received);
		REQUIRE(response);
		CHECK(response->xor_mapped_address == peer_address);
		CHECK(response->mapped_address == server_address);
	}

	SECTION("stun: binding success without XOR-MAPPED-ADDRESS")
	{
		auto received = buffer_of(bytes("010100002112a4420102030405060708090a0b0c"));
		const auto response = client.expect<stun::binding::success>(stun_id, received);
		REQUIRE_FALSE(response);
		CHECK(response.error() == errc::attribute_not_found);
	}
}

} // namespace
