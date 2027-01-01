#pragma once

/**
 * \file app/server_test/server.hpp
 * Server instantiated with the fakes
 */

#include <app/server_test/static_config.hpp>
#include <turner/server/server.hpp>

namespace turner::app_server_test
{

class host;

} // namespace turner::app_server_test

extern template class turner::server::server<turner::app_server_test::host, turner::app_server_test::static_config>;
