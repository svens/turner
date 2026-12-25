list(APPEND turner_simple_client_sources
	turner/simple_client/simple_client.hpp
)

list(APPEND turner_simple_client_test_sources
	turner/simple_client/stun.test.hpp
	turner/simple_client/simple_client.test.cpp
)

list(APPEND turner_fuzz_sources
	turner/simple_client/simple_client.fuzz.cpp
)
