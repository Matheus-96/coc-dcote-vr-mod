# Teste offline da porta que segue a mao (doorhold.cpp) com uma porta falsa nos enderecos do jogo.
add_executable(holdtest holdtest.cpp)
target_compile_definitions(holdtest PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN _CRT_SECURE_NO_WARNINGS)
target_include_directories(holdtest PRIVATE ${CMAKE_SOURCE_DIR}/src/cocvr)
target_link_libraries(holdtest PRIVATE minhook)
target_link_options(holdtest PRIVATE /DYNAMICBASE:NO /FIXED /BASE:0x400000)
