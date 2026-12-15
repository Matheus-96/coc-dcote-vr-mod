# Q2 do CoC Standalone: DLL ponte (cliente TCP da pose) e exe de teste D3D9, x86, para rodar no Wine do Quest.
add_library(cocxr_bridge SHARED bridge.cpp)
target_link_libraries(cocxr_bridge PRIVATE ws2_32)
set_target_properties(cocxr_bridge PROPERTIES MSVC_RUNTIME_LIBRARY "MultiThreaded")

add_executable(q2test WIN32 q2test.cpp)
target_link_libraries(q2test PRIVATE cocxr_bridge d3d9)
set_target_properties(q2test PROPERTIES MSVC_RUNTIME_LIBRARY "MultiThreaded")
