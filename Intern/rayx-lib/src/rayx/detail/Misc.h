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
