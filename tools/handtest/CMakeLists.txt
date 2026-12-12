# Teste offline da interacao pela mao (handuse.cpp) com pontos de acao e portas falsos nos enderecos do jogo.
add_executable(handtest handtest.cpp)
target_compile_definitions(handtest PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN _CRT_SECURE_NO_WARNINGS)
target_include_directories(handtest PRIVATE ${CMAKE_SOURCE_DIR}/src/cocvr)
target_link_libraries(handtest PRIVATE minhook)
target_link_options(handtest PRIVATE /DYNAMICBASE:NO /FIXED /BASE:0x400000)
