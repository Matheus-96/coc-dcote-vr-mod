# Teste offline do toque x segurar (holdmath.h).
add_executable(holdmathtest main.cpp)
target_include_directories(holdmathtest PRIVATE ${CMAKE_SOURCE_DIR}/src/cocvr)
