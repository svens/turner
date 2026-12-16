#pragma once

/**
 * \file app/server_test/recording.hpp
 * Recordings of server results
 */

#include <vector>

namespace turner::server_test
{

/// Recorded actions of input \a Event, oldest first
template <typename Event>
using recording = std::vector<typename Event::action>;

} // namespace turner::server_test
