#pragma once

#include <algorithm>
#include <array>
#include <cctype>
#include <complex>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <utility>
#include <variant>

namespace rayx::detail {

//////////////////////////////////////////////////////////////
// easy lambda overload
//////////////////////////////////////////////////////////////

template <class... Ts>
struct overload : Ts... {
    using Ts::operator()...;
};

//////////////////////////////////////////////////////////////
// variant_of
//////////////////////////////////////////////////////////////

template <typename T>
struct as_tuple {
    using type = std::tuple<T>;
};

template <typename... Ts>
struct as_tuple<std::tuple<Ts...>> {
    using type = std::tuple<Ts...>;
};

template <typename Tuple>
struct variant_of_tuple;

template <typename... Ts>
struct variant_of_tuple<std::tuple<Ts...>> {
    using type = std::variant<Ts...>;
};

/// The variant of all `Ts`, where a std::tuple stands for the types it lists. Such a tuple is only a list, nobody makes one: it says once
/// which types belong together, for the variant and for `contains_type_v` alike
template <typename... Ts>
using variant_of_t = typename variant_of_tuple<decltype(std::tuple_cat(std::declval<typename as_tuple<Ts>::type>()...))>::type;

//////////////////////////////////////////////////////////////
// variant_cat
//////////////////////////////////////////////////////////////

template <typename... Ts>
struct variant_cat;

template <typename... Ts>
struct variant_cat<std::variant<Ts...>> {
    using type = std::variant<Ts...>;
};

template <typename... Ts, typename... Us>
struct variant_cat<std::variant<Ts...>, std::variant<Us...>> {
    using type = std::variant<Ts..., Us...>;
};

template <typename... Ts, typename... Us, typename... Vars>
struct variant_cat<std::variant<Ts...>, std::variant<Us...>, Vars...> {
    using type = typename variant_cat<std::variant<Ts..., Us...>, Vars...>::type;
};

template <typename... Vars>
using variant_cat_t = typename variant_cat<Vars...>::type;

//////////////////////////////////////////////////////////////
// contains_type
//////////////////////////////////////////////////////////////

template <typename T, typename List>
struct contains_type;

template <typename T, template <typename...> typename List, typename... Ts>
struct contains_type<T, List<Ts...>> : std::disjunction<std::is_same<T, Ts>...> {};

/// whether `T` is one of the types of `List`, a std::tuple or a std::variant
template <typename T, typename List>
inline constexpr bool contains_type_v = contains_type<T, List>::value;

//////////////////////////////////////////////////////////////
// variant_contains
//////////////////////////////////////////////////////////////

template <typename T, typename Variant>
struct variant_contains;

template <typename T, typename... Ts>
struct variant_contains<T, std::variant<Ts...>> : std::disjunction<std::is_same<T, Ts>...> {};

template <typename T, typename Variant>
inline constexpr bool variant_contains_v = variant_contains<T, Variant>::value;

}  // namespace rayx::detail
