# Teste offline do IK (arms.cpp) com um registro de nos falso nos enderecos do jogo.
add_executable(armtest armtest.cpp)
target_compile_definitions(armtest PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN _CRT_SECURE_NO_WARNINGS)
target_include_directories(armtest PRIVATE ${CMAKE_SOURCE_DIR}/src/cocvr)
target_link_libraries(armtest PRIVATE minhook)
target_link_options(armtest PRIVATE /DYNAMICBASE:NO /FIXED /BASE:0x400000)
