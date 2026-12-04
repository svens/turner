#pragma once

/**
 * \file turner/field.hpp
 * Message content fields
 */

#include <turner/attribute.hpp>
#include <concepts>
#include <cstdint>
#include <optional>
#include <type_traits>
#include <utility>

namespace turner
{

namespace __field
{

template <typename T>
constexpr bool is_attribute = false;

template <typename Protocol, typename Value, uint16_t Type>
constexpr bool is_attribute<attribute_type<Protocol, Value, Type>> = true;

template <auto Attribute>
using native_of = typename decltype(Attribute)::value_type::native_type;

template <auto Attribute>
concept valued = is_attribute<std::remove_cv_t<decltype(Attribute)>> && !std::is_empty_v<native_of<Attribute>>;

template <auto Attribute>
concept valueless = is_attribute<std::remove_cv_t<decltype(Attribute)>> && std::is_empty_v<native_of<Attribute>>;

} // namespace __field

template <auto Attribute>
	requires __field::valued<Attribute>
class required;

namespace __field
{

template <typename T>
struct unwrap
{
	using type = T;
};

template <auto Attribute>
struct unwrap<required<Attribute>>
{
	using type = native_of<Attribute>;
};

template <typename T>
using unwrap_t = typename unwrap<std::remove_cvref_t<T>>::type;

template <typename From, typename To>
concept other_arithmetic = std::is_arithmetic_v<unwrap_t<From>>
	&& std::is_arithmetic_v<To>
	&& !std::same_as<unwrap_t<From>, To>;

template <typename T, typename U>
concept brace_constructible = requires(U &&value)
{
	T{std::forward<U>(value)};
};

template <typename U, typename Field>
concept converting_argument = !std::same_as<std::remove_cvref_t<U>, Field>
	&& !other_arithmetic<U, typename Field::native_type>
	&& std::convertible_to<U, typename Field::native_type>
	&& brace_constructible<typename Field::native_type, U>;

template <typename U, typename Field>
concept maybe_comparable = requires(const typename Field::native_type &native, const U &value)
{
	{ native == value } -> std::convertible_to<bool>;
};

template <typename U, typename Field>
concept comparable = !std::is_arithmetic_v<unwrap_t<U>> && maybe_comparable<U, Field>;

template <typename U, typename Field>
concept maybe_orderable = requires(const typename Field::native_type &native, const U &value)
{
	native <=> value;
};

template <typename U, typename Field>
concept orderable = !std::is_arithmetic_v<unwrap_t<U>> && maybe_orderable<U, Field>;

} // namespace __field

/**
 * Field that holds value of \a Attribute, which has one. Constructed from anything convertible to native type, field
 * of another attribute included, or from native type's non-explicit constructor arguments as <tt>{{args}}</tt>.
 * Arithmetic value converts to arithmetic native type at the call site; field of another attribute with arithmetic
 * native type converts only if native types are the same. Compared and ordered with anything its value compares and
 * orders with. Has no default constructor: omitting the field in a designated initializer fails to compile.
 */
template <auto Attribute>
	requires __field::valued<Attribute>
class required
{
public:

	/// Attribute of the field
	static constexpr auto attribute = Attribute;

	/// Native type of attribute value
	using native_type = __field::native_of<Attribute>;

	/// Construct with \a value
	template <typename U>
		requires __field::converting_argument<U, required>
	constexpr required (U &&value) noexcept
		: value_{std::forward<U>(value)}
	{
	}

	/// Construct with \a value
	constexpr required (const native_type &value) noexcept
		: value_{value}
	{
	}

	/// Return value
	[[nodiscard]] constexpr const native_type &operator* () const noexcept
	{
		return value_;
	}

	/// Return value, for member access
	[[nodiscard]] constexpr const native_type *operator-> () const noexcept
	{
		return &value_;
	}

	/// Return value
	[[nodiscard]] constexpr operator const native_type & () const noexcept
	{
		return value_;
	}

	/// Not available: field is always present
	explicit operator bool () const = delete;

	/// Return true if value of \a a equals \a b
	template <std::same_as<required> R, __field::comparable<required> U>
	[[nodiscard]] friend constexpr bool operator== (const R &a, const U &b) noexcept
	{
		return a.value_ == b;
	}

	/// Return ordering of value of \a a and \a b
	template <std::same_as<required> R, __field::orderable<required> U>
	[[nodiscard]] friend constexpr auto operator<=> (const R &a, const U &b) noexcept
	{
		return a.value_ <=> b;
	}

private:

	native_type value_;
};

/**
 * Field that holds value of \a Attribute, which has one, or nothing: \c std::optional of native type, constructed as
 * one.
 */
template <auto Attribute>
	requires __field::valued<Attribute>
class optional: public std::optional<__field::native_of<Attribute>>
{
public:

	/// Attribute of the field
	static constexpr auto attribute = Attribute;

	/// Native type of attribute value
	using native_type = __field::native_of<Attribute>;

	using std::optional<native_type>::optional;

	/// Construct with value of \a value, or empty if it holds none
	constexpr optional (const std::optional<native_type> &value) noexcept
		: std::optional<native_type>{value}
	{
	}

	using std::optional<native_type>::value_or;

	/// Not available: value refers to bytes it does not own, \a fallback temporary would be destroyed while
	/// returned value still refers to it.
	template <typename Fallback>
		requires __attribute_value::dangling_fallback<native_type, Fallback>
	native_type value_or (Fallback &&fallback) const & = delete;

	/// Not available: value refers to bytes it does not own, \a fallback temporary would be destroyed while
	/// returned value still refers to it.
	template <typename Fallback>
		requires __attribute_value::dangling_fallback<native_type, Fallback>
	native_type value_or (Fallback &&fallback) && = delete;

	/// Not available: test field before access
	void value () const = delete;

	/// Return true if \a a and \a b both hold no value, or equal values
	template <typename U>
		requires __field::maybe_comparable<U, optional>
	[[nodiscard]] friend constexpr bool operator== (const optional &a, const std::optional<U> &b) noexcept
	{
		return static_cast<const std::optional<native_type> &>(a) == b;
	}

	/// Return true if \a a and \a b both hold no value, or equal values
	template <typename U>
		requires __field::maybe_comparable<U, optional>
	[[nodiscard]] friend constexpr bool operator== (const std::optional<U> &a, const optional &b) noexcept
	{
		return a == static_cast<const std::optional<native_type> &>(b);
	}

	/// Return true if \a a and \a b both hold no value, or equal values
	template <std::same_as<optional> O, auto Other>
		requires __field::maybe_comparable<typename optional<Other>::native_type, optional>
	[[nodiscard]] friend constexpr bool operator== (const O &a, const optional<Other> &b) noexcept
	{
		return static_cast<const std::optional<native_type> &>(a)
			== static_cast<const std::optional<typename optional<Other>::native_type> &>(b);
	}

	/// Return ordering of \a a and \a b, holding no value ordered first
	template <typename U>
		requires __field::maybe_orderable<U, optional>
	[[nodiscard]] friend constexpr auto operator<=> (const optional &a, const std::optional<U> &b) noexcept
	{
		return static_cast<const std::optional<native_type> &>(a) <=> b;
	}

	/// Return ordering of \a a and \a b, holding no value ordered first
	template <std::same_as<optional> O, auto Other>
		requires __field::maybe_orderable<typename optional<Other>::native_type, optional>
	[[nodiscard]] friend constexpr auto operator<=> (const O &a, const optional<Other> &b) noexcept
	{
		return static_cast<const std::optional<native_type> &>(a)
			<=> static_cast<const std::optional<typename optional<Other>::native_type> &>(b);
	}
};

/**
 * Field that tells whether \a Attribute, which has no value, is present. Absent by default, constructed from \c bool
 * only. Tested in a condition; has no value to access or compare.
 */
template <auto Attribute>
	requires __field::valueless<Attribute>
class flag
{
public:

	/// Attribute of the field
	static constexpr auto attribute = Attribute;

	/// Construct field with \a Attribute absent
	constexpr flag () noexcept = default;

	/// Construct field with \a Attribute present if \a present
	template <std::same_as<bool> Bool>
	constexpr flag (Bool present) noexcept
		: present_{present}
	{
	}

	/// Return true if \a Attribute is present
	[[nodiscard]] constexpr explicit operator bool () const noexcept
	{
		return present_;
	}

private:

	bool present_ = false;
};

} // namespace turner
