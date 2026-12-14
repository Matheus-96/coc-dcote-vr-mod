# Auxiliar da GUI (fase 9b): informa no stdout os botoes apertados nos controles Touch.
add_executable(cocvr-capture capture.cpp)
target_compile_definitions(cocvr-capture PRIVATE XR_USE_PLATFORM_WIN32 XR_USE_GRAPHICS_API_D3D11 NOMINMAX WIN32_LEAN_AND_MEAN _CRT_SECURE_NO_WARNINGS)
target_link_libraries(cocvr-capture PRIVATE OpenXR::openxr_loader d3d11 dxgi)
