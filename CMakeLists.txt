cmake_minimum_required(VERSION 3.28)

project(turner LANGUAGES CXX)
include(cmake/project_version.cmake)
message(STATUS "${PROJECT_NAME} ${PROJECT_VERSION}")

option(TURNER_SERVER "Build server" ${PROJECT_IS_TOP_LEVEL})
option(TURNER_CLIENT "Build clients" ${PROJECT_IS_TOP_LEVEL})
option(TURNER_APPS "Build apps" ${PROJECT_IS_TOP_LEVEL})
option(TURNER_FUZZ "Build fuzz targets" OFF)

if(TURNER_APPS)
	set(TURNER_SERVER ON)
	set(TURNER_CLIENT ON)
endif()

include(cmake/cxx.cmake)
include(cmake/pal.cmake)

include(turner/list.cmake)
configure_file(
	turner/version.cpp.in
	version.cpp
	@ONLY
)
list(APPEND turner_sources
	${CMAKE_CURRENT_BINARY_DIR}/version.cpp
)
add_library(turner ${turner_sources})
add_library(turner::turner ALIAS turner)

target_include_directories(turner PUBLIC $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>)
target_link_libraries(turner PUBLIC pal::pal PRIVATE turner_cxx_warnings)

list(APPEND turner_test_libraries $<LINK_LIBRARY:WHOLE_ARCHIVE,turner::turner>)

if(TURNER_SERVER)
	add_library(turner_server ${turner_server_sources})
	add_library(turner::server ALIAS turner_server)
	target_link_libraries(turner_server PUBLIC turner::turner PRIVATE turner_cxx_warnings)

	list(APPEND turner_test_sources ${turner_server_test_sources})
	list(APPEND turner_test_libraries $<LINK_LIBRARY:WHOLE_ARCHIVE,turner::server>)
endif()

if(TURNER_CLIENT)
	add_library(turner_simple_client INTERFACE ${turner_simple_client_sources})
	add_library(turner::simple_client ALIAS turner_simple_client)
	target_link_libraries(turner_simple_client INTERFACE turner::turner)

	list(APPEND turner_test_sources ${turner_simple_client_test_sources})
	list(APPEND turner_test_libraries turner::simple_client)
endif()

if(TURNER_APPS)
	include(app/list.cmake)

	add_library(turner_app_common STATIC ${turner_app_common_sources})
	target_link_libraries(turner_app_common PUBLIC turner::turner PRIVATE turner_cxx_warnings)

	list(APPEND turner_test_sources ${turner_app_common_test_sources})
	list(APPEND turner_test_libraries turner_app_common)

	add_executable(turner-server ${turner_app_server_sources})
	target_link_libraries(turner-server PRIVATE turner_cxx_warnings turner_app_common turner::server)
endif()

if(PROJECT_IS_TOP_LEVEL)
	include(cmake/tidy.cmake)
	include(cmake/test.cmake)

	add_executable(turner-test ${turner_test_sources})
	target_link_libraries(turner-test PRIVATE turner_cxx_test ${turner_test_libraries})
	set_target_properties(turner-test PROPERTIES LINK_LIBRARIES_STRATEGY REORDER_FREELY)
	add_test(NAME turner-test COMMAND turner-test --skip-benchmarks)
	set_tests_properties(turner-test PROPERTIES
		ENVIRONMENT LLVM_PROFILE_FILE=${CMAKE_CURRENT_BINARY_DIR}/coverage/turner-test.profraw
	)

	if(TURNER_APPS)
		add_library(turner_app_server_test_fakes STATIC ${turner_app_server_test_fakes_sources})
		target_link_libraries(turner_app_server_test_fakes PUBLIC turner::server PRIVATE turner_cxx_warnings)

		add_executable(turner-server_test ${turner_app_server_test_sources})
		target_link_libraries(turner-server_test PRIVATE
			turner_cxx_test
			turner_app_server_test_fakes
			turner::simple_client
			$<LINK_LIBRARY:WHOLE_ARCHIVE,turner::server>
		)
		add_test(NAME turner-server_test COMMAND turner-server_test --skip-benchmarks)
		set_tests_properties(turner-server_test PROPERTIES
			ENVIRONMENT LLVM_PROFILE_FILE=${CMAKE_CURRENT_BINARY_DIR}/coverage/turner-server_test.profraw
		)

		add_executable(turner-server_e2e ${turner_app_server_e2e_sources})
		target_link_libraries(turner-server_e2e PRIVATE turner_cxx_warnings turner_app_common turner::simple_client)
		target_compile_definitions(turner-server_e2e PRIVATE
			__turner_server_path="$<TARGET_FILE:turner-server>"
		)
		target_compile_options(turner-server_e2e PRIVATE
			$<$<CXX_COMPILER_ID:Clang,AppleClang>:-fno-profile-instr-generate -fno-coverage-mapping>
		)
		add_dependencies(turner-server_e2e turner-server)
		add_test(NAME turner-server_e2e COMMAND turner-server_e2e --trace)
		set_tests_properties(turner-server_e2e PROPERTIES
			ENVIRONMENT LLVM_PROFILE_FILE=${CMAKE_CURRENT_BINARY_DIR}/coverage/turner-server_e2e-%p.profraw
		)
	endif()

	if(TURNER_FUZZ)
		foreach(source IN LISTS turner_fuzz_sources)
			if(NOT source MATCHES "\\.fuzz\\.cpp$")
				continue()
			endif()
			cmake_path(GET source STEM fuzz_stem)
			add_executable(turner-${fuzz_stem}_fuzz ${source})
			target_link_libraries(turner-${fuzz_stem}_fuzz PRIVATE turner::turner)
			target_link_options(turner-${fuzz_stem}_fuzz PRIVATE -fsanitize=fuzzer)
		endforeach()
	endif()
endif()
