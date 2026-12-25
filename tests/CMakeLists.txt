include(Dependencies)
include(GoogleTest)
dataflow_fetch_googletest()

# Unit tests of the library: one executable, every TEST registered separately with CTest.
add_executable(dataflow_tests
    core/inference_test.cpp
    core/result_test.cpp
    core/schema_test.cpp
    core/value_test.cpp
    expr/compiled_expression_test.cpp
    expr/lexer_test.cpp
    expr/parser_test.cpp
    io/chunk_reader_test.cpp
    io/csv_reader_test.cpp
    io/csv_writer_test.cpp
    version_test.cpp
)
target_link_libraries(dataflow_tests PRIVATE dataflow::dataflow dataflow::options GTest::gtest_main)
target_compile_definitions(dataflow_tests PRIVATE DATAFLOW_EXPECTED_VERSION="${PROJECT_VERSION}")
gtest_discover_tests(dataflow_tests DISCOVERY_MODE PRE_TEST)

# Allocation counting replaces the global operator new, which applies to a whole program, so it
# gets its own executable.
add_executable(dataflow_allocation_tests expr/allocation_test.cpp)
target_link_libraries(dataflow_allocation_tests PRIVATE dataflow::dataflow dataflow::options GTest::gtest_main)
gtest_discover_tests(dataflow_allocation_tests DISCOVERY_MODE PRE_TEST)

# Smoke tests of the command-line program. Real end-to-end tests come with #21.
add_test(NAME cli.version COMMAND dataflow_cli --version)
set_tests_properties(cli.version PROPERTIES
    PASS_REGULAR_EXPRESSION "^dataflow ${PROJECT_VERSION}\n$")

add_test(NAME cli.help COMMAND dataflow_cli --help)
set_tests_properties(cli.help PROPERTIES PASS_REGULAR_EXPRESSION "^Usage: dataflow")

add_test(NAME cli.unknown_argument_is_a_usage_error COMMAND dataflow_cli --no-such-option)
set_tests_properties(cli.unknown_argument_is_a_usage_error PROPERTIES WILL_FAIL ON)
