#pragma once

/**
 * \file app/server_test/server.hpp
 * Server instantiated with the fakes
 */

#include <app/server_test/static_config.hpp>
#include <turner/server/server.hpp>

namespace turner::server_test
{

class host;

} // namespace turner::server_test

extern template class turner::server::server<turner::server_test::host, turner::server_test::static_config>;
