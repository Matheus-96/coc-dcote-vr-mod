add_library(cocvr SHARED cocvr.cpp)
set_target_properties(cocvr PROPERTIES SUFFIX ".asi" PREFIX "")
target_compile_definitions(cocvr PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN _CRT_SECURE_NO_WARNINGS)
target_link_libraries(cocvr PRIVATE minhook)
