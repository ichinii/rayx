#pragma once

#include <algorithm>
#include <array>
#include <cctype>
#include <complex>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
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
// variant_contains
//////////////////////////////////////////////////////////////

template <typename T, typename Variant>
struct variant_contains;

template <typename T, typename... Ts>
struct variant_contains<T, std::variant<Ts...>> : std::disjunction<std::is_same<T, Ts>...> {};

template <typename T, typename Variant>
inline constexpr bool variant_contains_v = variant_contains<T, Variant>::value;

//////////////////////////////////////////////////////////////
// variant_dispatch
//////////////////////////////////////////////////////////////

/// calls fn(std::type_identity<T>{}) with the alternative T that `Variant` has at `index`, without needing a value of it
template <typename Variant, typename Fn>
void variant_dispatch(const size_t index, Fn&& fn) {
    [&]<size_t... I>(std::index_sequence<I...>) {
        ((I == index ? fn(std::type_identity<std::variant_alternative_t<I, Variant>>{}) : void()), ...);
    }(std::make_index_sequence<std::variant_size_v<Variant>>{});
}

}  // namespace rayx::detail
