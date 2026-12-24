#include <turner/server/stun/binding.hpp>
#include <utility>

namespace turner::server
{

reply make_binding_response (
	received<turn, stun::binding::request> &&request,
	const transport_address &remote,
	std::span<std::byte> response) noexcept
{
	const auto written = std::move(request).to_success(response, {.xor_mapped_address = remote}).finish();
	return {.data = *written};
}

} // namespace turner::server
