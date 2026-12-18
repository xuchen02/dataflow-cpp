add_executable(dataflow_cli main.cpp)
set_target_properties(dataflow_cli PROPERTIES OUTPUT_NAME dataflow)
target_link_libraries(dataflow_cli PRIVATE dataflow::dataflow dataflow::options)
