add_library(cocvr SHARED cocvr.cpp vr.cpp input.cpp armprobe.cpp arms.cpp doorprobe.cpp handuse.cpp doorhold.cpp lightprobe.cpp albedo.cpp shadow.cpp skyprobe.cpp wheel.cpp subs.cpp meleeprobe.cpp melee.cpp vrbridge.cpp cull.cpp)
set_target_properties(cocvr PROPERTIES SUFFIX ".asi" PREFIX "")
target_compile_definitions(cocvr PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN _CRT_SECURE_NO_WARNINGS XR_USE_PLATFORM_WIN32 XR_USE_GRAPHICS_API_D3D12)
target_link_libraries(cocvr PRIVATE minhook OpenXR::openxr_loader d3d12 dxgi ws2_32)
