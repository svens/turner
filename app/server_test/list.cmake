list(APPEND turner_app_server_test_fakes_sources
	app/server_test/client.hpp
	app/server_test/host.hpp
	app/server_test/host.cpp
	app/server_test/network.hpp
	app/server_test/network.cpp
	app/server_test/recording.hpp
	app/server_test/server.hpp
	app/server_test/server.cpp
	app/server_test/static_config.hpp
	app/server_test/transport.hpp
	app/server_test/violation.hpp
)

list(APPEND turner_app_server_test_sources
	app/server_test/network.test.cpp
	app/server_test/scenario/test.hpp
	app/server_test/scenario/datagram.test.cpp
	app/server_test/scenario/message.test.cpp
	app/server_test/scenario/stream.test.cpp
	app/server_test/violation.cpp

	# MSTURN
	app/server_test/scenario/msturn/allocate.test.cpp
	app/server_test/scenario/msturn/mturn.test.cpp

	# STUN
	app/server_test/scenario/stun/binding.test.cpp
)
