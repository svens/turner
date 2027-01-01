#include <app/server_test/network.hpp>
#include <algorithm>
#include <limits>
#include <utility>

namespace turner::app_server_test
{

pal::net::ip::port_type network::next_remote_port () noexcept
{
	return next_remote_port_++;
}

void network::send_to (
	const pal::net::ip::udp::endpoint &source,
	const pal::net::ip::udp::endpoint &destination,
	std::span<const std::byte> data)
{
	datagrams.push_back(
	{
		.sequence = ++sequence_,
		.source = source,
		.destination = destination,
		.data = {data.begin(), data.end()},
	});
}

std::size_t network::connect (const pal::net::ip::tcp::endpoint &remote, const pal::net::ip::tcp::endpoint &local)
{
	connections.push_back({.remote = remote, .local = local});
	return connections.size() - 1;
}

void network::send (std::size_t index, std::span<const std::byte> data)
{
	auto &to_host = connections[index].to_host;
	to_host.data.insert(to_host.data.end(), data.begin(), data.end());
	++sequence_;
	if (to_host.unseen_send == 0)
	{
		to_host.unseen_send = sequence_;
	}
}

void network::close (std::size_t index) noexcept
{
	connections[index].to_host.unseen_close = ++sequence_;
}

std::optional<network::event> network::take (std::span<const pal::net::ip::udp::endpoint> destinations)
{
	const auto found = std::ranges::find_if(datagrams, [destinations](const auto &item)
	{
		return std::ranges::contains(destinations, item.destination);
	});
	auto lowest = found != datagrams.end() ? found->sequence : (std::numeric_limits<sequence_type>::max)();

	std::optional<std::size_t> stream{};
	for (std::size_t index = 0; index < connections.size(); ++index)
	{
		const auto &to_host = connections[index].to_host;
		const auto unseen = to_host.unseen_send != 0 ? to_host.unseen_send : to_host.unseen_close;
		if (unseen != 0 && unseen < lowest)
		{
			lowest = unseen;
			stream = index;
		}
	}

	if (stream)
	{
		auto &to_host = connections[*stream].to_host;
		if (to_host.unseen_send != 0)
		{
			to_host.unseen_send = 0;
			return stream_bytes_arrived{*stream};
		}
		to_host.unseen_close = 0;
		return stream_closed{*stream};
	}

	if (found != datagrams.end())
	{
		event taken = datagram_arrived{std::move(*found)};
		datagrams.erase(found);
		return taken;
	}

	return std::nullopt;
}

} // namespace turner::app_server_test
