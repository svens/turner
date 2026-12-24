#include <turner/test.hpp>
#include <turner/simple_client/simple_client.hpp>
#include <turner/error.hpp>
#include <turner/protocol_error.hpp>
#include <turner/stun.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <span>

namespace
{

using turner::stun;
using turner::simple_client::make_binding_request;
using turner::simple_client::parse_binding_response;
using turner_test::buffer_of;
using turner_test::bytes;
using turner_test::hex;
using turner_test::stun_id;

TEST_CASE("simple_client: binding")
{
	SECTION("request")
	{
		auto buffer = turner_test::make_buffer();
		const auto request = make_binding_request(buffer, stun_id);
		CHECK(hex(request) == "000100002112a4420102030405060708090a0b0c");
	}

	SECTION("request: buffer too small")
	{
		auto buffer = turner_test::make_array<stun::header_size - 1>();
		CHECK(make_binding_request(buffer, stun_id) == turner_test::failed(turner::errc::buffer_too_small));
	}

	constexpr stun::transaction_id rfc5769_id = bytes("b7e7a701bc34d686fa87dfae");
	const auto parse = [](std::span<const std::byte> message, const stun::transaction_id &id)
	{
		auto buffer = buffer_of(message);
		return parse_binding_response(buffer, buffer.size(), id);
	};

	SECTION("success: IPv4")
	{
		const auto response = parse(turner_test::rfc5769::ipv4_response, rfc5769_id);
		REQUIRE(response);
		CHECK(response->xor_mapped_address == turner_test::peer_address);
	}

	SECTION("success: IPv6")
	{
		const auto response = parse(turner_test::rfc5769::ipv6_response, rfc5769_id);
		REQUIRE(response);
		CHECK(response->xor_mapped_address == turner_test::rfc5769_ipv6_address);
	}

	SECTION("success: with MAPPED-ADDRESS")
	{
		constexpr auto message = bytes(
			"01010018" "2112a442" "01020304" "05060708" "090a0b0c"
			"00010008" "00018055" "c0000201"
			"00200008" "0001a147" "e112a643"
		);
		const auto response = parse(message, stun_id);
		REQUIRE(response);
		CHECK(response->xor_mapped_address == turner_test::peer_address);
	}

	SECTION("success: unknown comprehension-required attribute")
	{
		constexpr auto message = bytes(
			"01010010" "2112a442" "01020304" "05060708" "090a0b0c"
			"00200008" "0001a147" "e112a643"
			"00310000"
		);
		const auto response = parse(message, stun_id);
		REQUIRE_FALSE(response);
		CHECK(response.error() == turner::errc::unknown_attribute);
	}

	SECTION("success: without XOR-MAPPED-ADDRESS")
	{
		const auto response = parse(bytes("010100002112a4420102030405060708090a0b0c"), stun_id);
		REQUIRE_FALSE(response);
		CHECK(response.error() == turner::errc::attribute_not_found);
	}

	SECTION("failure")
	{
		const auto response = parse(turner_test::stun_message::binding_error, stun_id);
		REQUIRE_FALSE(response);
		CHECK(response.error() == turner::protocol_errc::unauthorized);
	}

	SECTION("failure: without ERROR-CODE")
	{
		const auto response = parse(bytes("011100002112a4420102030405060708090a0b0c"), stun_id);
		REQUIRE_FALSE(response);
		CHECK(response.error() == turner::errc::attribute_not_found);
	}

	SECTION("another transaction")
	{
		const auto response = parse(turner_test::rfc5769::ipv4_response, stun_id);
		REQUIRE_FALSE(response);
		CHECK(response.error() == turner::errc::transaction_id_mismatch);
	}

	SECTION("not a Binding response")
	{
		const auto response = parse(turner_test::stun_message::binding_indication, stun_id);
		REQUIRE_FALSE(response);
		CHECK(response.error() == turner::errc::unexpected_message_type);
	}

	SECTION("incomplete")
	{
		const std::span message{turner_test::stun_message::binding_error};
		const auto response = parse(message.first(message.size() - 1), stun_id);
		REQUIRE_FALSE(response);
		CHECK(response.error() == turner::errc::incomplete);
	}
}

} // namespace
