#pragma once

/**
 * \file app/server_test/recording.hpp
 * Recordings of server results
 */

#include <vector>

namespace turner::server_test
{

/// Recorded results of input \a Event, oldest first
template <typename Event>
using recording = std::vector<typename Event::result>;

} // namespace turner::server_test
