list(APPEND turner_sources
	turner/__wire.hpp
	turner/attribute.hpp
	turner/dispatcher.hpp
	turner/error.hpp
	turner/error.cpp
	turner/field.hpp
	turner/integrity.hpp
	turner/integrity.cpp
	turner/method.hpp
	turner/msturn.hpp
	turner/msturn.cpp
	turner/protocol_error.hpp
	turner/protocol_error.cpp
	turner/reader.hpp
	turner/session.hpp
	turner/session.cpp
	turner/stun.hpp
	turner/stun.cpp
	turner/turn.hpp
	turner/turn.cpp
	turner/uri.hpp
	turner/uri.cpp
	turner/value.hpp
	turner/version.hpp
	turner/writer.hpp
)

list(APPEND turner_test_sources
	turner/bench.hpp
	turner/test.hpp
	turner/attribute.test.cpp
	turner/dispatcher.test.cpp
	turner/error.test.cpp
	turner/field.test.cpp
	turner/integrity.test.cpp
	turner/method.test.cpp
	turner/msturn.bench.cpp
	turner/msturn.test.cpp
	turner/protocol_error.test.cpp
	turner/reader.test.cpp
	turner/session.test.cpp
	turner/stun.bench.cpp
	turner/stun.test.cpp
	turner/turn.bench.cpp
	turner/turn.test.cpp
	turner/uri.test.cpp
	turner/value.test.cpp
	turner/version.test.cpp
	turner/writer.test.cpp
)

list(APPEND turner_fuzz_sources
	turner/fuzz.hpp
	turner/msturn.fuzz.cpp
	turner/session.fuzz.cpp
	turner/stun.fuzz.cpp
	turner/turn.fuzz.cpp
	turner/uri.fuzz.cpp
)

include(turner/server/list.cmake)
include(turner/simple_client/list.cmake)
