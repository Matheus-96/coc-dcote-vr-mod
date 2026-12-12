# Teste offline do raio do controle contra o painel (panelray.h).
add_executable(lighttest lighttest.cpp)
target_compile_definitions(lighttest PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN _CRT_SECURE_NO_WARNINGS)
target_include_directories(lighttest PRIVATE ${CMAKE_SOURCE_DIR}/src/cocvr)
