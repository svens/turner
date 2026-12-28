#include <turner/test.hpp>
#include <turner/server/stun/binding.hpp>
#include <catch2/catch_test_macros.hpp>

namespace
{

using turner_test::peer_address;

TEST_CASE("server/stun/binding")
{
	CHECK(turner::server::make_binding_success(peer_address).xor_mapped_address == peer_address);
}

} // namespace
