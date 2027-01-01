#include <app/server_test/host.hpp>
#include <app/server_test/server.hpp>
#include <app/server_test/static_config.hpp>
#include <turner/server/id.hpp>
#include <turner/server/input_context.hpp>
#include <turner/server/msturn/handler.hpp>
#include <turner/server/observe.hpp>
#include <turner/server/server.hpp>
#include <turner/server/server_context.hpp>
#include <turner/server/session.hpp>
#include <turner/server/slot_table.hpp>
#include <turner/server/stun/handler.hpp>
#include <turner/stun.hpp>

template class turner::server::basic_id<turner::server::client_channel_tag>;
template class turner::server::slot_table<
	turner::server::client_channel_tag,
	turner::server::session,
	turner::app_server_test::static_config::max_client_channels
>;
template struct turner::server::request<turner::stun::binding::request>;
template struct turner::server::response<turner::stun::binding::success>;
template struct turner::server::server_context<turner::app_server_test::host, turner::app_server_test::static_config>;
template struct turner::server::input_context<turner::app_server_test::host, turner::app_server_test::static_config>;
template class turner::server::stun_handler<turner::app_server_test::host, turner::app_server_test::static_config>;
template class turner::server::msturn_handler<turner::app_server_test::host, turner::app_server_test::static_config>;
template class turner::server::server<turner::app_server_test::host, turner::app_server_test::static_config>;
