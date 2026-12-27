#pragma once

/**
 * \file turner/fuzz.hpp
 * Fuzz target helpers
 * \internal
 */

#include <turner/__wire.hpp>
#include <turner/attribute.hpp>
#include <turner/dispatcher.hpp>
#include <turner/error.hpp>
#include <turner/field.hpp>
#include <turner/integrity.hpp>
#include <turner/method.hpp>
#include <turner/protocol_error.hpp>
#include <turner/reader.hpp>
#include <turner/writer.hpp>
#include <pal/result.hpp>
#include <algorithm>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <limits>
#include <memory>
#include <ranges>
#include <span>
#include <string_view>
#include <system_error>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

namespace turner_fuzz
{

inline constexpr size_t read_check_limit = 4096;

inline void require (bool condition)
{
	if (!condition)
	{
		std::abort();
	}
}

inline void touch (std::span<const std::byte> bytes)
{
	volatile std::byte sink{};
	for (const auto byte: bytes)
	{
		sink = sink ^ byte;
	}
}

inline bool same_bytes (std::span<const std::byte> a, std::span<const std::byte> b)
{
	return a.size() == b.size() && (a.empty() || std::memcmp(a.data(), b.data(), a.size()) == 0);
}

inline bool inside (std::span<const std::byte> part, std::span<const std::byte> whole)
{
	return std::less_equal<>{}(whole.data(), part.data())
		&& std::less_equal<>{}(part.data() + part.size(), whole.data() + whole.size());
}

inline void check_view (std::span<const std::byte> view, std::span<const std::byte> message)
{
	require(inside(view, message));
	touch(view);
}

template <typename T>
void check_value (const T &value, std::span<const std::byte> message)
{
	if constexpr (std::ranges::borrowed_range<T> && std::convertible_to<const T &, std::span<const std::byte>>)
	{
		check_view(value, message);
	}
	else if constexpr (std::same_as<T, std::string_view>)
	{
		check_view(std::as_bytes(std::span{value}), message);
	}
	else if constexpr (requires { value.code; value.reason; })
	{
		check_view(std::as_bytes(std::span{value.reason}), message);
	}
	else if constexpr (requires { value.family; value.error; })
	{
		check_value(value.error, message);
	}
}

template <typename T>
bool same_value (const T &a, const T &b)
{
	if constexpr (requires { a.code; a.reason; })
	{
		return a.code == b.code && a.reason == b.reason;
	}
	else if constexpr (requires { a.family; a.error; })
	{
		return a.family == b.family && same_value(a.error, b.error);
	}
	else if constexpr (requires { { a == b } -> std::convertible_to<bool>; })
	{
		return a == b;
	}
	else
	{
		static_assert(std::ranges::range<T>, "native type needs comparison here");
		return std::ranges::equal(a, b);
	}
}

template <typename T>
bool same (const pal::result<T> &a, const pal::result<T> &b)
{
	if (a.has_value() != b.has_value())
	{
		return false;
	}
	if (!a)
	{
		return a.error() == b.error();
	}
	return same_value(*a, *b);
}

class byte_buffer
{
public:

	byte_buffer () = default;

	explicit byte_buffer (std::span<const std::byte> bytes, size_t tailroom = 0)
		: data_{std::make_unique_for_overwrite<std::byte[]>(bytes.size() + tailroom)}
		, size_{bytes.size() + tailroom}
	{
		if (!bytes.empty())
		{
			std::memcpy(data_.get(), bytes.data(), bytes.size());
		}
		if (tailroom != 0)
		{
			std::memset(data_.get() + bytes.size(), 0xa5, tailroom);
		}
	}

	byte_buffer (const byte_buffer &) = delete;
	byte_buffer (byte_buffer &&) noexcept = default;
	byte_buffer &operator= (byte_buffer &&) noexcept = default;
	byte_buffer &operator= (const byte_buffer &) = delete;
	~byte_buffer () = default;

	[[nodiscard]] std::byte *data () const noexcept
	{
		return data_.get();
	}

	[[nodiscard]] size_t size () const noexcept
	{
		return size_;
	}

	[[nodiscard]] std::byte *begin () const noexcept
	{
		return data_.get();
	}

	[[nodiscard]] std::byte *end () const noexcept
	{
		return data_.get() + size_;
	}

private:

	std::unique_ptr<std::byte[]> data_;
	size_t size_ = 0;
};

inline byte_buffer copy_of (std::span<const std::byte> bytes, size_t tailroom = 0)
{
	return byte_buffer{bytes, tailroom};
}

inline bool failed_with (std::error_code error, turner::errc expected)
{
	return error == turner::make_error_code(expected);
}

template <typename T>
T valid (pal::result<T> &&result)
{
	require(result.has_value());
	return std::move(*result);
}

template <auto Attribute, typename Reader>
void read_attribute (const Reader &reader, const auto &list_value, std::span<const std::byte> message)
{
	using value_type = typename decltype(Attribute)::value_type;
	using native_type = typename value_type::native_type;

	const auto single = reader.read(Attribute);
	require(same(list_value, single));
	if (single)
	{
		check_value(*single, message);
	}

	const auto each = reader.read_each(Attribute);
	if (each.begin() != each.end())
	{
		require(same(*each.begin(), single));
		for (const auto value: each)
		{
			if (value)
			{
				check_value(*value, message);
			}
		}
	}
	else
	{
		require(!single && failed_with(single.error(), turner::errc::attribute_not_found));
	}

	if constexpr (!std::is_empty_v<native_type> && std::is_default_constructible_v<native_type>)
	{
		const auto fallback = reader.read_or(Attribute, native_type{});
		if (single || !failed_with(single.error(), turner::errc::attribute_not_found))
		{
			require(same(fallback, single));
		}
		else
		{
			require(fallback.has_value());
		}
	}
}

template <auto... Attribute, typename Reader>
void read_attributes (const Reader &reader, std::span<const std::byte> message)
{
	constexpr auto list = turner::attributes<Attribute...>;
	if (message.size() <= read_check_limit)
	{
		const auto values = reader.read(list);
		[&]<size_t... I>(std::index_sequence<I...>)
		{
			(read_attribute<Attribute>(reader, std::get<I>(values), message), ...);
		}(std::index_sequence_for<decltype(Attribute)...>{});
	}

	std::vector<uint16_t> types;
	for (const auto attribute: reader.wire_attributes())
	{
		types.push_back(attribute.type);
		check_view(attribute.value, message);
	}
	for (const auto type: reader.unknown(list))
	{
		require(std::ranges::find(types, type) != types.end());
		require(turner::__wire::comprehension_required(type));
		require(((type != decltype(Attribute)::type) && ...));
	}

	touch(std::as_bytes(std::span{reader.transaction_id()}));
}

template <typename Reader, typename Key>
void check_verify (const Reader &reader, Key &key)
{
	const auto result = reader.verify(key);
	if (result)
	{
		require(reader.integrity() != turner::integrity_algorithm::none);
		return;
	}
	require(failed_with(result.error(), turner::errc::integrity_missing)
		|| failed_with(result.error(), turner::errc::integrity_mismatch));
	if (reader.integrity() == turner::integrity_algorithm::none)
	{
		require(failed_with(result.error(), turner::errc::integrity_missing));
	}
}

template <typename Reader, typename... Key>
void check_integrity (const Reader &reader, Key &...keys)
{
	(check_verify(reader, keys), ...);
}

template <typename Protocol>
std::span<const std::byte> parse_twice (std::span<const std::byte> input, byte_buffer &buffer)
{
	buffer = copy_of(input);
	const auto parsed = Protocol::parse(buffer, input.size());

	auto tailed = copy_of(input, 16);
	const auto tailed_parsed = Protocol::parse(tailed, input.size());

	require(same_bytes(buffer, input));
	require(same_bytes(std::span{tailed}.first(input.size()), input));

	require(parsed.has_value() == tailed_parsed.has_value());
	if (!parsed)
	{
		require(parsed.error() == tailed_parsed.error());
		return {};
	}
	require(parsed->size() <= input.size());
	require(parsed->size() == tailed_parsed->size());
	require(parsed->type() == tailed_parsed->type());
	return std::span{buffer}.first(parsed->size());
}

template <typename ValueType>
struct rewritten
{
	template <typename T>
	static bool same (const T &original, const T &written)
	{
		return same_value(original, written);
	}
};

struct content_expectation
{
	size_t error_position = std::numeric_limits<size_t>::max();
	std::error_code error{};
	bool too_many = false;
	bool missing = false;
};

template <typename Field, typename Reader>
void expect_field (const Reader &reader, content_expectation &expected)
{
	auto each = reader.read_each(Field::attribute);
	auto value = each.begin();
	size_t position = 0;
	size_t count = 0;
	for (const auto attribute: reader.wire_attributes())
	{
		if (attribute.type == Field::attribute.type)
		{
			const auto result = *value;
			++value;
			++count;
			if (!result && position < expected.error_position)
			{
				expected.error_position = position;
				expected.error = result.error();
			}
			if constexpr (!turner::__field::is_repeated<Field>)
			{
				break;
			}
		}
		++position;
	}
	if constexpr (turner::__field::is_repeated<Field>)
	{
		expected.too_many = expected.too_many || count > Field::capacity;
	}
	else if constexpr (turner::__field::is_required<Field>)
	{
		expected.missing = expected.missing || count == 0;
	}
}

template <typename Field, typename Reader>
void check_field (const Field &field, const Reader &reader, std::span<const std::byte> message)
{
	if constexpr (turner::__field::is_repeated<Field>)
	{
		size_t index = 0;
		for (const auto value: reader.read_each(Field::attribute))
		{
			require(value.has_value() && index < field.size() && same_value(field[index], *value));
			check_value(field[index], message);
			++index;
		}
		require(index == field.size());
	}
	else
	{
		const auto single = reader.read(Field::attribute);
		require(single || failed_with(single.error(), turner::errc::attribute_not_found));
		if constexpr (turner::__field::is_required<Field>)
		{
			require(single && same_value(*field, *single));
			check_value(*field, message);
		}
		else if constexpr (turner::__field::is_optional<Field>)
		{
			require(field.has_value() == single.has_value());
			if (field)
			{
				require(same_value(*field, *single));
				check_value(*field, message);
			}
		}
		else
		{
			require(static_cast<bool>(field) == single.has_value());
		}
	}
}

template <typename Field>
size_t attribute_count (const Field &field)
{
	if constexpr (turner::__field::is_repeated<Field>)
	{
		return field.size();
	}
	else if constexpr (turner::__field::is_required<Field>)
	{
		return 1;
	}
	else if constexpr (turner::__field::is_optional<Field>)
	{
		return field.has_value() ? 1 : 0;
	}
	else
	{
		return static_cast<bool>(field) ? 1 : 0;
	}
}

template <typename... Content>
std::vector<uint16_t> field_types_of ()
{
	std::vector<uint16_t> types;
	const auto append = [&]<typename... Field>(turner::__message_content::field_list<Field...>)
	{
		(types.push_back(Field::attribute.type), ...);
	};
	(append(turner::__message_content::fields<Content>{}), ...);
	return types;
}

template <typename Field, typename Compare>
bool same_field (const Field &a, const Field &b, Compare compare)
{
	if constexpr (turner::__field::is_repeated<Field>)
	{
		return std::ranges::equal(a, b, compare);
	}
	else if constexpr (turner::__field::is_required<Field>)
	{
		return compare(*a, *b);
	}
	else if constexpr (turner::__field::is_optional<Field>)
	{
		return a.has_value() == b.has_value() && (!a || compare(*a, *b));
	}
	else
	{
		return static_cast<bool>(a) == static_cast<bool>(b);
	}
}

template <typename Content, typename F>
void for_each_field (const Content &content, F &&f)
{
	turner::__message_content::apply_members<turner::__message_content::field_count<Content>()>(
		content,
		[&](const auto &...field) { (f(field), ...); }
	);
}

template <typename Content, typename F>
void for_each_field_pair (const Content &a, const Content &b, F &&f)
{
	constexpr auto count = turner::__message_content::field_count<Content>();
	turner::__message_content::apply_members<count>(a, [&](const auto &...field_a)
	{
		turner::__message_content::apply_members<count>(b, [&](const auto &...field_b)
		{
			(f(field_a, field_b), ...);
		});
	});
}

template <typename Content>
void require_same_fields (const Content &a, const Content &b)
{
	for_each_field_pair(a, b, [](const auto &x, const auto &y)
	{
		require(same_field(x, y, [](const auto &p, const auto &q) { return same_value(p, q); }));
	});
}

template <typename Protocol, typename Content>
pal::result<std::span<const std::byte>> write_content (
	const Content &content,
	const typename Protocol::transaction_id &id,
	std::span<std::byte> buffer)
{
	if constexpr (turner::__message_content::has_method_message<Content>)
	{
		return turner::message_writer<Protocol>{buffer, id, content}.finish();
	}
	else
	{
		return turner::message_writer<Protocol>{buffer, id, uint16_t{0x0001}}.write(content).finish();
	}
}

template <typename Content>
consteval uint16_t written_type () noexcept
{
	if constexpr (turner::__message_content::has_method_message<Content>)
	{
		return turner::__message_content::base_of<Content>::type;
	}
	else
	{
		return 0x0001;
	}
}

template <typename Content, typename Protocol>
pal::result<Content> rewrite (
	const Content &content,
	const turner::message_reader<Protocol> &reader,
	std::span<std::byte> buffer)
{
	const auto message = write_content<Protocol>(content, reader.transaction_id(), buffer);
	require(message.has_value());

	auto exact = copy_of({}, message->size());
	const auto exact_message = write_content<Protocol>(content, reader.transaction_id(), exact);
	require(exact_message.has_value() && same_bytes(*exact_message, *message));
	auto smaller = copy_of({}, message->size() - 1);
	const auto failed = write_content<Protocol>(content, reader.transaction_id(), smaller);
	require(!failed && failed_with(failed.error(), turner::errc::buffer_too_small));

	const auto parsed = Protocol::parse(buffer, message->size());
	require(parsed.has_value());
	require(parsed->type() == written_type<Content>());
	require(parsed->transaction_id() == reader.transaction_id());
	std::vector<uint16_t> expected_types;
	for_each_field(content, [&](const auto &field)
	{
		expected_types.insert(expected_types.end(), attribute_count(field), field.attribute.type);
	});
	std::vector<uint16_t> written_types;
	for (const auto attribute: parsed->wire_attributes())
	{
		written_types.push_back(attribute.type);
	}
	require(written_types == expected_types);
	return parsed->template read<Content>();
}

template <typename Content, typename Protocol>
void check_content (
	const turner::message_reader<Protocol> &reader,
	std::span<const std::byte> message,
	std::span<std::byte> first_buffer,
	std::span<std::byte> second_buffer)
{
	content_expectation expected;
	[&]<typename... Field>(turner::__message_content::field_list<Field...>)
	{
		(expect_field<Field>(reader, expected), ...);
	}(turner::__message_content::fields<Content>{});

	const auto content = reader.template read<Content>();
	if (expected.error)
	{
		require(!content && content.error() == expected.error);
		return;
	}
	if (expected.too_many)
	{
		require(!content && failed_with(content.error(), turner::errc::too_many_attributes));
		return;
	}
	if (expected.missing)
	{
		require(!content && failed_with(content.error(), turner::errc::attribute_not_found));
		return;
	}
	require(content.has_value());
	for_each_field(*content, [&](const auto &field) { check_field(field, reader, message); });

	const auto first = rewrite(*content, reader, first_buffer);
	require(first.has_value());
	for_each_field_pair(*content, *first, [](const auto &a, const auto &b)
	{
		using value_type = typename decltype(std::remove_cvref_t<decltype(a)>::attribute)::value_type;
		const auto same = [](const auto &x, const auto &y)
		{
			return rewritten<value_type>::same(x, y);
		};
		require(same_field(a, b, same));
	});

	const auto second = rewrite(*first, reader, second_buffer);
	require(second.has_value());
	require_same_fields(*first, *second);
}

template <typename... Content, typename Protocol>
void check_contents (const turner::message_reader<Protocol> &reader, std::span<const std::byte> message)
{
	if (message.size() > read_check_limit)
	{
		return;
	}
	const auto size = 2 * reader.size() + 256;
	auto first = copy_of({}, size);
	auto second = copy_of({}, size);
	(check_content<Content>(reader, message, first, second), ...);
}

template <typename... Content, typename Protocol>
void check_unknown (const turner::message_reader<Protocol> &reader)
{
	const auto known = field_types_of<Content...>();
	turner::attribute_type_list expected;
	for (const auto attribute: reader.wire_attributes())
	{
		if (expected.size() == turner::attribute_type_list::capacity)
		{
			break;
		}
		if (attribute.type < 0x8000
			&& std::ranges::find(known, attribute.type) == known.end()
			&& std::ranges::find(expected, attribute.type) == expected.end())
		{
			expected.push_back(attribute.type);
		}
	}
	require(std::ranges::equal(reader.template unknown<Content...>(), expected));
}

enum class dispatched
{
	none,
	message,
	unhandled_request,
	unhandled_other,
};

template <typename Protocol>
struct dispatch_state
{
	std::span<std::byte> buffer;
	uint16_t type;
	typename Protocol::transaction_id id;
	dispatched called = dispatched::none;
	std::error_code error{};
};

template <typename Protocol>
void check_failure_response (
	const dispatch_state<Protocol> &state,
	const pal::result<std::span<const std::byte>> &response)
{
	require(response.has_value());
	const auto parsed = Protocol::parse(state.buffer, response->size());
	require(parsed.has_value());
	require(parsed->type() == turner::__method::response_type<Protocol, turner::message_class::failure>(state.type));
	require(parsed->transaction_id() == state.id);
}

template <typename Content, typename Dispatcher, typename F>
auto on_message (Dispatcher dispatcher, const F &callable)
{
	if constexpr (turner::__message_content::has_method_message<Content>)
	{
		return std::move(dispatcher).template on<Content>(callable);
	}
	else
	{
		return dispatcher;
	}
}

template <typename First, typename... Rest, typename Dispatcher, typename F>
auto on_each (Dispatcher dispatcher, const F &callable)
{
	auto next = on_message<First>(std::move(dispatcher), callable);
	if constexpr (sizeof...(Rest) == 0)
	{
		return next;
	}
	else
	{
		return on_each<Rest...>(std::move(next), callable);
	}
}

template <typename... Content, typename Protocol>
void check_dispatch (const turner::message_reader<Protocol> &reader, std::span<const std::byte> message)
{
	auto expected = dispatched::none;
	auto expected_error = turner::make_error_code(turner::errc::unexpected_message_type);
	const auto expect = [&]<typename M>()
	{
		if constexpr (turner::__message_content::has_method_message<M>)
		{
			if (reader.type() == M::type)
			{
				if (const auto content = reader.template read<M>())
				{
					expected = dispatched::message;
				}
				else
				{
					expected_error = content.error();
				}
			}
		}
	};
	(expect.template operator()<Content>(), ...);
	if (expected == dispatched::none)
	{
		expected = turner::__method::is_request<Protocol>(reader.type())
			? dispatched::unhandled_request
			: dispatched::unhandled_other;
	}

	auto buffer = copy_of(message, 64);
	const auto parsed = valid(Protocol::parse(buffer, message.size()));
	dispatch_state<Protocol> state{.buffer = buffer, .type = parsed.type(), .id = parsed.transaction_id()};

	on_each<Content...>(turner::message_dispatcher<Protocol>{}, [&state](auto received)
		{
			using message_type = typename decltype(received)::message_type;
			state.called = dispatched::message;
			require(message_type::type == state.type);
			const auto content = received.reader().template read<message_type>();
			require(content.has_value());
			require_same_fields(*received, *content);
			if constexpr (requires
				{
					std::move(received).to_failure({.error_code = turner::protocol_errc::bad_request});
				})
			{
				check_failure_response(
					state,
					std::move(received).to_failure({.error_code = turner::protocol_errc::bad_request}).finish()
				);
			}
		})
		.on_unhandled_request([&state](auto request, const std::error_code &error)
		{
			state.called = dispatched::unhandled_request;
			state.error = error;
			require(request.reader().type() == state.type);
			check_failure_response(
				state,
				std::move(request).to_failure({.error_code = turner::protocol_errc::bad_request}).finish()
			);
		})
		.on_unhandled_other([&state](const auto &other, const std::error_code &error)
		{
			state.called = dispatched::unhandled_other;
			state.error = error;
			require(other.type() == state.type);
		})
		.dispatch(parsed)
	;

	require(state.called == expected);
	require(expected == dispatched::message || state.error == expected_error);
}

template <typename... Content>
struct contents
{
	template <typename Protocol>
	static void check (const turner::message_reader<Protocol> &reader, std::span<const std::byte> message)
	{
		check_contents<Content...>(reader, message);
		check_dispatch<Content...>(reader, message);
	}
};

} // namespace turner_fuzz
