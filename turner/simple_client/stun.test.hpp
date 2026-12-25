#pragma once

/**
 * \file turner/simple_client/stun.test.hpp
 * STUN method fixtures
 * \internal
 */

#include <turner/test.hpp>
#include <turner/stun.hpp>

namespace turner_test::simple_client
{

struct stun_binding
{
	using protocol_type = turner::stun;
	using method = turner::stun::binding;
	static constexpr auto &transaction_id = stun_id;
	static constexpr auto request_bytes = bytes("000100002112a4420102030405060708090a0b0c");
	static constexpr auto &indication_bytes = stun_message::binding_indication;

	static method::request request () noexcept
	{
		return {};
	}

	static method::indication indication () noexcept
	{
		return {};
	}

	static method::success success () noexcept
	{
		return {.xor_mapped_address = peer_address};
	}
};

} // namespace turner_test::simple_client
