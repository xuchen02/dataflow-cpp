add_library(dataflow
    core/inference.cpp
    core/schema.cpp
    core/value.cpp
    expr/evaluate.cpp
    expr/expression.cpp
    expr/lexer.cpp
    expr/parser.cpp
    expr/type_check.cpp
    expr/type_set.cpp
    io/chunk_reader.cpp
    io/csv_reader.cpp
    io/csv_writer.cpp
    version.cpp
)
add_library(dataflow::dataflow ALIAS dataflow)

target_include_directories(dataflow PUBLIC
    $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
)
target_link_libraries(dataflow PRIVATE dataflow::options)
target_compile_features(dataflow PUBLIC cxx_std_20)
target_compile_definitions(dataflow PRIVATE DATAFLOW_VERSION="${PROJECT_VERSION}")
