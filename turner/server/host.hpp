#pragma once

/**
 * \file turner/server/host.hpp
 * Hooks the server calls on its host
 */

#include <type_traits>

namespace turner::server
{

/// Host of the server: provides the hooks the server calls
template <typename T>
concept host = std::is_class_v<T>;

} // namespace turner::server
