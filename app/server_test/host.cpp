#include <app/server_test/host.hpp>
#include <app/server_test/transport.hpp>
#include <app/server_test/violation.hpp>
#include <turner/error.hpp>
#include <turner/msturn.hpp>
#include <algorithm>
#include <array>
#include <span>
#include <variant>
#include <vector>

namespace turner::server_test
{

namespace
{

constexpr std::size_t max_inputs_per_run = 1000;

// TODO(svens): placeholders until the server provides buffer constants over all protocols (turn/msturn max_headroom,
// max_tailroom, max_payload)
constexpr std::size_t max_datagram_size = 2048;
constexpr std::size_t datagram_offset = 64;
constexpr std::size_t response_buffer_size = 2048;

} // namespace

void host::run ()
{
	const std::array service_endpoints{udp_v4::service_endpoint(), udp_v6::service_endpoint()};
	inputs_ = 0;

	while (const auto item = network_.take(service_endpoints))
	{
		std::visit([this](const auto &event) { on(event); }, *item);
	}
}

void host::clear_recordings () noexcept
{
	service_datagram_results.clear();
	service_stream_opened_results.clear();
	service_stream_data_results.clear();
	service_stream_closed_inputs.clear();
	client_channel_close_calls.clear();
	action_bytes_.clear();
}

void host::hook (const server::client_channel_close &request) noexcept
{
	if (input_close_call_count_ < input_close_calls_.size())
	{
		input_close_calls_[input_close_call_count_] = request.channel;
	}
	++input_close_call_count_;
}

void host::on (const network::datagram_arrived &event)
{
	const auto &datagram = event.received;
	if (datagram.data.size() > max_datagram_size)
	{
		return;
	}

	std::array<std::byte, datagram_offset + max_datagram_size> buffer{};
	const auto payload = std::span{buffer}.subspan(datagram_offset, datagram.data.size());
	std::ranges::copy(datagram.data, payload.begin());
	const auto result = server_.on(now_, server::service_datagram
	{
		.local = datagram.destination,
		.remote = datagram.source,
		.buffer = buffer,
		.payload = payload,
	});
	after_input();

	if (const auto *reply = std::get_if<server::reply>(&result.action))
	{
		network_.send_to(datagram.destination, datagram.source, reply->data);
	}
	record(service_datagram_results, result);
	apply_closes();
}

void host::on (const network::stream_bytes_arrived &event)
{
	const auto index = event.index;
	auto &connection = network_.connections[index];
	auto &channel = channel_of(index);

	if (!connection.from_host.closed && channel == server::client_channel_id{})
	{
		const auto pseudo_tls = msturn::parse_pseudo_tls(connection.to_host.data);
		if (!pseudo_tls && pseudo_tls.error() == errc::incomplete)
		{
			return;
		}

		const auto result = server_.on(now_, server::service_stream_opened
		{
			.local = connection.local,
			.remote = connection.remote,
		});
		after_input();
		service_stream_opened_results.push_back(result);
		apply_closes();

		if (const auto *accept = std::get_if<server::service_stream_opened::accept>(&result.action))
		{
			if (accept->channel == server::client_channel_id{}
				|| accept->channel.index() >= client_channels.size()
				|| client_channels[accept->channel.index()] != server::client_channel_id{})
			{
				violation("accepted client channel {} is not free", accept->channel.index());
			}
			channel = accept->channel;
			client_channels[channel.index()] = channel;
			channel_connections_[channel.index()] = index;
			if (pseudo_tls)
			{
				auto &from_host = connection.from_host.data;
				from_host.insert(
					from_host.end(),
					msturn::pseudo_tls_server_hello.begin(),
					msturn::pseudo_tls_server_hello.end()
				);
				auto &to_host = connection.to_host.data;
				const auto size = static_cast<std::ptrdiff_t>(msturn::pseudo_tls_client_hello_size);
				to_host.erase(to_host.begin(), to_host.begin() + size);
			}
		}
		else
		{
			connection.from_host.closed = true;
		}
	}

	feed(index);
}

void host::feed (std::size_t index)
{
	auto &connection = network_.connections[index];
	auto &to_host = connection.to_host.data;
	auto &from_host = connection.from_host.data;
	const auto &channel = channel_of(index);
	std::array<std::byte, response_buffer_size> response{};

	while (!connection.from_host.closed && !to_host.empty())
	{
		const auto result = server_.on(now_, server::service_stream_data
		{
			.channel = channel,
			.received = to_host,
			.response = response,
		});
		after_input();
		record(service_stream_data_results, result);

		if (const auto *reply = std::get_if<server::reply>(&result.action))
		{
			from_host.insert(from_host.end(), reply->data.begin(), reply->data.end());
		}
		apply_closes();

		const auto *consumed = std::get_if<server::service_stream_data::consumed>(&result.size);
		if (consumed == nullptr)
		{
			break;
		}
		if (consumed->size > to_host.size())
		{
			violation("consumed {} of {} received bytes", consumed->size, to_host.size());
		}
		to_host.erase(to_host.begin(), to_host.begin() + static_cast<std::ptrdiff_t>(consumed->size));
	}

	if (connection.from_host.closed)
	{
		to_host.clear();
	}
}

void host::on (const network::stream_closed &event)
{
	const auto index = event.index;
	auto &connection = network_.connections[index];
	const auto channel = channel_of(index);
	connection.to_host.data.clear();

	if (channel != server::client_channel_id{})
	{
		server_.on(now_, server::service_stream_closed{.channel = channel});
		service_stream_closed_inputs.push_back(channel);
		release(channel);
		after_input();
		apply_closes();
	}
}

template <typename Result>
void host::record (std::vector<Result> &recording, Result result)
{
	if (auto *reply = std::get_if<server::reply>(&result.action))
	{
		reply->data = action_bytes_.emplace_back(reply->data.begin(), reply->data.end());
	}
	recording.push_back(result);
}

void host::after_input ()
{
	if (++inputs_ > max_inputs_per_run)
	{
		violation("run exceeded {} inputs", max_inputs_per_run);
	}

	if (input_close_call_count_ > input_close_calls_.size())
	{
		violation("{} client channel close calls in one input", input_close_call_count_);
	}

	for (const auto channel: std::span{input_close_calls_}.first(input_close_call_count_))
	{
		if (channel.index() >= client_channels.size() || client_channels[channel.index()] != channel)
		{
			violation("client channel close of channel {} that is not live", channel.index());
		}
		client_channels[channel.index()] = {};
		client_channel_close_calls.push_back(channel);
	}
}

void host::apply_closes ()
{
	const auto calls = std::span{input_close_calls_}.first(input_close_call_count_);
	input_close_call_count_ = 0;
	for (const auto channel: calls)
	{
		network_.connections[channel_connections_[channel.index()]].from_host.closed = true;
		release(channel);
	}
}

void host::release (server::client_channel_id channel)
{
	client_channels[channel.index()] = {};
	channel_of(channel_connections_[channel.index()]) = {};
}

server::client_channel_id &host::channel_of (std::size_t index)
{
	if (connection_channels_.size() <= index)
	{
		connection_channels_.resize(index + 1);
	}
	return connection_channels_[index];
}

} // namespace turner::server_test
