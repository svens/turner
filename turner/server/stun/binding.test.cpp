#include <turner/server/test.hpp>
#include <turner/server/stun/binding.hpp>
#include <turner/stun.hpp>
#include <turner/turn.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <span>
#include <utility>

namespace
{

using turner::stun;
using turner::turn;
using turner_test::peer_address;
using turner_test::server::respond;

TEST_CASE("server/stun/binding")
{
	auto response = respond<turn>(stun::binding::request{}, [](auto request, std::span<std::byte> response)
	{
		return turner::server::make_binding_response(std::move(request), peer_address, response);
	});
	CHECK(response.read<stun::binding::success>().xor_mapped_address == peer_address);
}

} // namespace
