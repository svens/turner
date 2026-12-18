list(APPEND turner_server_sources
	turner/server/event.hpp
	turner/server/host.hpp
	turner/server/id.hpp
	turner/server/server.hpp
	turner/server/session.hpp
	turner/server/slot_table.hpp
	turner/server/static_config.hpp
)

list(APPEND turner_server_test_sources
	turner/server/id.test.cpp
	turner/server/slot_table.test.cpp
)
