list(APPEND turner_app_server_e2e_sources
	app/server_e2e/case.hpp
	app/server_e2e/check.hpp
	app/server_e2e/client.hpp
	app/server_e2e/driver.hpp
	app/server_e2e/driver.cpp
	app/server_e2e/main.cpp
	app/server_e2e/message.hpp
	app/server_e2e/process.hpp
	app/server_e2e/process.cpp
	app/server_e2e/process.posix.cpp
	app/server_e2e/process.windows.cpp
	app/server_e2e/server.hpp
	app/server_e2e/server.cpp
	app/server_e2e/static_config.hpp
	app/server_e2e/trace.hpp
	app/server_e2e/trace.cpp
	app/server_e2e/watchdog.hpp
	app/server_e2e/watchdog.cpp

	# Process
	app/server_e2e/scenario/startup.cpp

	# Transport
	app/server_e2e/scenario/datagram.cpp
	app/server_e2e/scenario/stream.cpp

	# STUN
	app/server_e2e/scenario/stun/binding.cpp
)
