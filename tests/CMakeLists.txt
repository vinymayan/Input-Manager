# Projeto de testes independente da lógica pura de InputLogic/.
# Não usa vcpkg nem CommonLib: compila só os testes e src/InputLogic/*.cpp.
cmake_minimum_required(VERSION 3.21)
project(InputManagerLogicTests CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

enable_testing()

file(GLOB TEST_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp")
file(GLOB LOGIC_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/../src/InputLogic/*.cpp")

add_executable(InputManagerLogicTests ${TEST_SOURCES} ${LOGIC_SOURCES})
target_include_directories(InputManagerLogicTests PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/../include"
    "${CMAKE_CURRENT_SOURCE_DIR}")

if(MSVC)
    target_compile_options(InputManagerLogicTests PRIVATE /W4 /permissive- /utf-8)
else()
    target_compile_options(InputManagerLogicTests PRIVATE -Wall -Wextra)
endif()

add_test(NAME logic COMMAND InputManagerLogicTests)
