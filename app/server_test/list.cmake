list(APPEND turner_app_server_test_fakes_sources
	app/server_test/host.hpp
	app/server_test/host.cpp
	app/server_test/recording.hpp
	app/server_test/server.hpp
	app/server_test/server.cpp
	app/server_test/static_config.hpp
	app/server_test/violation.hpp
)

list(APPEND turner_app_server_test_sources
	app/server_test/server.test.cpp
	app/server_test/violation.cpp
)
