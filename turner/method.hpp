#pragma once

/**
 * \file turner/method.hpp
 * Protocol methods
 */

#include <turner/attribute.hpp>
#include <turner/field.hpp>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <type_traits>
#include <utility>

namespace turner
{

/// Message class, encoded by protocol together with method number into message type
enum class message_class: uint8_t
{
	request, ///< Request
	indication, ///< Indication
	success, ///< Success response
	failure, ///< Error response
};

namespace __method
{

template <typename Protocol, uint16_t Number, typename Self, message_class Class>
struct message
{
	static_assert(std::same_as<typename Self::protocol_type, Protocol> && Self::method_number == Number);

	using protocol_type = Protocol;
	using method_type = Self;
	static constexpr uint16_t type = Protocol::message_type(Number, Class);
};

template <typename Protocol, message_class Class>
	requires (Class == message_class::success || Class == message_class::failure)
constexpr uint16_t response_type (uint16_t type) noexcept
{
	return Protocol::message_type(Protocol::method_number(type), Class);
}

template <typename Protocol>
constexpr bool is_request (uint16_t type) noexcept
{
	return type == Protocol::message_type(Protocol::method_number(type), message_class::request);
}

} // namespace __method

/**
 * Method \a Number of \a Protocol, base of \a Self. Each nested message struct of \a Self derives from its
 * <tt>*_type</tt> base, which carries \c protocol_type, \c method_type (\a Self) and \c type (message type number
 * from <tt>Protocol::message_type</tt>); a message class without nested struct has no message.
 */
template <typename Protocol, uint16_t Number, typename Self>
	requires (Number <= Protocol::max_method_number)
struct method
{
	/// Protocol of the method
	using protocol_type = Protocol;

	/// Method number
	static constexpr uint16_t method_number = Number;

	/// Base of nested \c request
	using request_type = __method::message<Protocol, Number, Self, message_class::request>;

	/// Base of nested \c success
	using success_type = __method::message<Protocol, Number, Self, message_class::success>;

	/// Base of nested \c failure
	using failure_type = __method::message<Protocol, Number, Self, message_class::failure>;

	/// Base of nested \c indication
	using indication_type = __method::message<Protocol, Number, Self, message_class::indication>;

private:

	method () = default;
	friend Self;
};

namespace __message_content
{

template <typename T>
constexpr bool is_method_message = false;

template <typename Protocol, uint16_t Number, typename Self, message_class Class>
constexpr bool is_method_message<__method::message<Protocol, Number, Self, Class>> = true;

inline constexpr size_t max_fields = 16;

template <typename T, typename Content>
concept strict_base_of = std::is_base_of_v<T, Content> && !std::same_as<T, Content>;

template <typename Content>
struct member_probe
{
	template <typename T>
		requires __field::field<T> || strict_base_of<T, Content>
	operator T () const noexcept;
};

template <typename Content>
struct base_probe
{
	template <typename T>
		requires strict_base_of<T, Content>
	operator T () const noexcept;
};

template <typename Content>
struct method_message_probe
{
	template <typename T>
		requires strict_base_of<T, Content> && is_method_message<T>
	operator T () const noexcept;
};

template <typename Content>
struct other_base_probe
{
	template <typename T>
		requires strict_base_of<T, Content> && (!is_method_message<T>)
	operator T () const noexcept;
};

struct any_member
{
	template <typename T>
	operator T () const noexcept;
};

template <typename Content, typename... Head, size_t... I>
consteval bool initializable (std::index_sequence<I...>) noexcept
{
	return requires
	{
		Content{Head{}..., (static_cast<void>(I), member_probe<Content>{})...};
	};
}

template <typename Content, size_t... I>
consteval bool initializable_past (std::index_sequence<I...>) noexcept
{
	return requires
	{
		Content{(static_cast<void>(I), member_probe<Content>{})..., any_member{}};
	};
}

inline constexpr size_t no_count = static_cast<size_t>(-1);

template <typename Content, size_t N = max_fields + 2>
consteval size_t initializer_count () noexcept
{
	if constexpr (initializable<Content>(std::make_index_sequence<N>{}))
	{
		if constexpr (N == max_fields + 2 || initializable_past<Content>(std::make_index_sequence<N>{}))
		{
			return no_count;
		}
		else
		{
			return N;
		}
	}
	else if constexpr (N == 0)
	{
		return no_count;
	}
	else
	{
		return initializer_count<Content, N - 1>();
	}
}

enum class base_kind
{
	none,
	method_message,
	other,
};

template <typename Content, size_t N, typename... Base>
consteval bool bases_first () noexcept
{
	if constexpr (N < sizeof...(Base))
	{
		return false;
	}
	else
	{
		return initializable<Content, Base...>(std::make_index_sequence<N - sizeof...(Base)>{});
	}
}

template <typename Content>
consteval base_kind base_kind_of () noexcept
{
	constexpr size_t n = initializer_count<Content>();
	if constexpr (!bases_first<Content, n, base_probe<Content>>())
	{
		return base_kind::none;
	}
	else if constexpr (bases_first<Content, n, method_message_probe<Content>>()
		&& !bases_first<Content, n, other_base_probe<Content>>()
		&& !bases_first<Content, n, base_probe<Content>, base_probe<Content>>())
	{
		return base_kind::method_message;
	}
	else
	{
		return base_kind::other;
	}
}

template <typename Content>
consteval size_t field_count () noexcept
{
	if constexpr (!std::is_class_v<Content> || !std::is_aggregate_v<Content> || !std::is_copy_assignable_v<Content>)
	{
		return no_count;
	}
	else
	{
		constexpr size_t n = initializer_count<Content>();
		if constexpr (n == no_count)
		{
			return no_count;
		}
		else
		{
			constexpr auto base = base_kind_of<Content>();
			constexpr size_t count = base == base_kind::method_message ? n - 1 : n;
			return base == base_kind::other || count > max_fields ? no_count : count;
		}
	}
}

template <typename Content>
constexpr bool has_method_message = base_kind_of<Content>() == base_kind::method_message;

template <size_t N, typename T, typename F>
constexpr decltype(auto) apply_members (T &value, F &&f) noexcept
{
	if constexpr (N == 0)
	{
		return f();
	}
	else if constexpr (N == 1)
	{
		auto &[m0] = value;
		return f(m0);
	}
	else if constexpr (N == 2)
	{
		auto &[m0, m1] = value;
		return f(m0, m1);
	}
	else if constexpr (N == 3)
	{
		auto &[m0, m1, m2] = value;
		return f(m0, m1, m2);
	}
	else if constexpr (N == 4)
	{
		auto &[m0, m1, m2, m3] = value;
		return f(m0, m1, m2, m3);
	}
	else if constexpr (N == 5)
	{
		auto &[m0, m1, m2, m3, m4] = value;
		return f(m0, m1, m2, m3, m4);
	}
	else if constexpr (N == 6)
	{
		auto &[m0, m1, m2, m3, m4, m5] = value;
		return f(m0, m1, m2, m3, m4, m5);
	}
	else if constexpr (N == 7)
	{
		auto &[m0, m1, m2, m3, m4, m5, m6] = value;
		return f(m0, m1, m2, m3, m4, m5, m6);
	}
	else if constexpr (N == 8)
	{
		auto &[m0, m1, m2, m3, m4, m5, m6, m7] = value;
		return f(m0, m1, m2, m3, m4, m5, m6, m7);
	}
	else if constexpr (N == 9)
	{
		auto &[m0, m1, m2, m3, m4, m5, m6, m7, m8] = value;
		return f(m0, m1, m2, m3, m4, m5, m6, m7, m8);
	}
	else if constexpr (N == 10)
	{
		auto &[m0, m1, m2, m3, m4, m5, m6, m7, m8, m9] = value;
		return f(m0, m1, m2, m3, m4, m5, m6, m7, m8, m9);
	}
	else if constexpr (N == 11)
	{
		auto &[m0, m1, m2, m3, m4, m5, m6, m7, m8, m9, m10] = value;
		return f(m0, m1, m2, m3, m4, m5, m6, m7, m8, m9, m10);
	}
	else if constexpr (N == 12)
	{
		auto &[m0, m1, m2, m3, m4, m5, m6, m7, m8, m9, m10, m11] = value;
		return f(m0, m1, m2, m3, m4, m5, m6, m7, m8, m9, m10, m11);
	}
	else if constexpr (N == 13)
	{
		auto &[m0, m1, m2, m3, m4, m5, m6, m7, m8, m9, m10, m11, m12] = value;
		return f(m0, m1, m2, m3, m4, m5, m6, m7, m8, m9, m10, m11, m12);
	}
	else if constexpr (N == 14)
	{
		auto &[m0, m1, m2, m3, m4, m5, m6, m7, m8, m9, m10, m11, m12, m13] = value;
		return f(m0, m1, m2, m3, m4, m5, m6, m7, m8, m9, m10, m11, m12, m13);
	}
	else if constexpr (N == 15)
	{
		auto &[m0, m1, m2, m3, m4, m5, m6, m7, m8, m9, m10, m11, m12, m13, m14] = value;
		return f(m0, m1, m2, m3, m4, m5, m6, m7, m8, m9, m10, m11, m12, m13, m14);
	}
	else
	{
		static_assert(N == max_fields);
		auto &[m0, m1, m2, m3, m4, m5, m6, m7, m8, m9, m10, m11, m12, m13, m14, m15] = value;
		return f(m0, m1, m2, m3, m4, m5, m6, m7, m8, m9, m10, m11, m12, m13, m14, m15);
	}
}

template <typename... Field>
struct field_list
{
};

struct collect_types
{
	template <typename... Member>
	constexpr field_list<Member...> operator() (Member &...) const noexcept
	{
		return {};
	}
};

template <typename Content>
using fields = decltype(apply_members<field_count<Content>()>(std::declval<Content &>(), collect_types{}));

template <typename... Field>
consteval bool valid_fields (field_list<Field...>) noexcept
{
	if constexpr ((__field::field<Field> && ...))
	{
		return __attribute_list::distinct<Field::attribute.type...>();
	}
	else
	{
		return false;
	}
}

template <typename Content>
consteval bool valid () noexcept
{
	if constexpr (field_count<Content>() == no_count)
	{
		return false;
	}
	else
	{
		return (field_count<Content>() > 0 || has_method_message<Content>) && valid_fields(fields<Content>{});
	}
}

template <typename Protocol, typename... Field>
consteval bool usable_fields (field_list<Field...>) noexcept
{
	return (usable_with<decltype(Field::attribute), Protocol> && ...);
}

template <typename Protocol, uint16_t Number, typename Self, message_class Class>
__method::message<Protocol, Number, Self, Class> deduce_base (
	const __method::message<Protocol, Number, Self, Class> &) noexcept;

template <typename Content>
using base_of = decltype(deduce_base(std::declval<const Content &>()));

template <typename Content>
concept request_content = std::same_as<base_of<Content>, typename base_of<Content>::method_type::request_type>;

template <typename Content>
concept indication_content = std::same_as<base_of<Content>, typename base_of<Content>::method_type::indication_type>;

template <typename Content>
concept success_content = std::same_as<base_of<Content>, typename base_of<Content>::method_type::success_type>;

template <typename Content>
concept failure_content = std::same_as<base_of<Content>, typename base_of<Content>::method_type::failure_type>;

template <typename Content, typename Protocol>
concept usable = usable_fields<Protocol>(fields<Content>{})
	&& ((!has_method_message<Content>) || usable_with<base_of<Content>, Protocol>);

template <typename Content, typename... Field>
constexpr Content empty (field_list<Field...>) noexcept
{
	if constexpr (has_method_message<Content>)
	{
		return Content{base_of<Content>{}, __field::access::empty<Field>()...};
	}
	else
	{
		return Content{__field::access::empty<Field>()...};
	}
}

template <typename Content, typename Result, typename... Field>
constexpr Result make () noexcept
{
	return std::expected<void, typename Result::error_type>{}.transform([]() noexcept
	{
		return empty<Content>(field_list<Field...>{});
	});
}

} // namespace __message_content

/**
 * True if \a T is a message content struct: aggregate of a limited number of fields (\ref required, \ref optional,
 * \ref flag, \ref repeated), without base or with nested message base of \ref method only, with at least one field or
 * the base. No attribute has more than one field.
 */
template <typename T>
concept message_content = __message_content::valid<T>();

} // namespace turner
