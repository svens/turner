list(APPEND turner_server_sources
	turner/server/dispatch.hpp
	turner/server/event.hpp
	turner/server/host.hpp
	turner/server/id.hpp
	turner/server/input_context.hpp
	turner/server/observe.hpp
	turner/server/protocol_handler.hpp
	turner/server/server.hpp
	turner/server/server_context.hpp
	turner/server/session.hpp
	turner/server/slot_table.hpp
	turner/server/static_config.hpp

	# MSTURN
	turner/server/msturn/handler.hpp

	# STUN
	turner/server/stun/handler.hpp
	turner/server/stun/binding.hpp
	turner/server/stun/binding.cpp
)

list(APPEND turner_server_test_sources
	turner/server/id.test.cpp
	turner/server/slot_table.test.cpp

	# STUN
	turner/server/stun/binding.test.cpp
)
