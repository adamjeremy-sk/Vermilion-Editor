# a comment
cmake_minimum_required(VERSION 3.20)
project(sample LANGUAGES CXX)
set(NAMES "one;two ${OTHER}" CACHE STRING "text")
if(NOT WIN32 AND EXISTS ${PATH})
  add_executable(sample main.cpp)
  target_link_libraries(sample PRIVATE $<BUILD_INTERFACE:other>)
endif()
#[[ a longer
comment ]]
