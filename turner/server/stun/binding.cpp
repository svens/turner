#include <turner/server/stun/binding.hpp>

namespace turner::server
{

stun::binding::success make_binding_success (const transport_address &remote) noexcept
{
	return {.xor_mapped_address = remote};
}

} // namespace turner::server
