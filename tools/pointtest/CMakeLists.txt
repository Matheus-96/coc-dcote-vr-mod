# Teste offline do raio do controle contra o painel (panelray.h).
add_executable(pointtest pointtest.cpp)
target_compile_definitions(pointtest PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN _CRT_SECURE_NO_WARNINGS)
target_include_directories(pointtest PRIVATE ${CMAKE_SOURCE_DIR}/src/cocvr)
