cmake_minimum_required(VERSION 3.20)
project(NestEnpack LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
add_library(Clipper2 STATIC
  libs/CPP/Clipper2Lib/src/clipper.engine.cpp
  libs/CPP/Clipper2Lib/src/clipper.offset.cpp
  libs/CPP/Clipper2Lib/src/clipper.rectclip.cpp
)
target_include_directories(Clipper2 PUBLIC libs/CPP/Clipper2Lib/include)
add_library(NestEnpack SHARED NestEnpack.cpp)
set_target_properties(NestEnpack PROPERTIES PREFIX "" SUFFIX ".cpg")
target_include_directories(NestEnpack PRIVATE libs/CPP/Clipper2Lib/include)
target_compile_definitions(NestEnpack PRIVATE NOMINMAX _WIN32_WINNT=0x0601 UNICODE _UNICODE)
target_link_libraries(NestEnpack PRIVATE Clipper2 ole32 oleaut32 user32 comctl32 ole32 uuid shlwapi)
