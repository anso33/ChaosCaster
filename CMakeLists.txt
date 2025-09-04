cmake_minimum_required(VERSION 3.14)
project(
    ChaosCaster
    VERSION 1.0.0
    LANGUAGES CXX
)

# C++ 설정
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# vcpkg toolchain 사용
if(NOT DEFINED CMAKE_TOOLCHAIN_FILE)
  set(CMAKE_TOOLCHAIN_FILE "${CMAKE_SOURCE_DIR}/lib/vcpkg/scripts/buildsystems/vcpkg.cmake"
    CACHE STRING "")
endif()

#src
file(GLOB_RECURSE SRC_FILES ${PROJECT_SOURCE_DIR}/src/*.cpp)

# 실행파일
add_executable(ChaosCaster ${SRC_FILES})

# 필요한 라이브러리
find_package(Boost REQUIRED COMPONENTS asio beast filesystem lockfree)
find_package(spdlog REQUIRED)
find_package(spdlog CONFIG REQUIRED)
find_package(nlohmann_json CONFIG REQUIRED)
find_package(fmt CONFIG REQUIRED)
find_package(concurrentqueue CONFIG REQUIRED)

target_include_directories(ChaosCaster PRIVATE
  ${CMAKE_SOURCE_DIR}/src
#   ${CMAKE_SOURCE_DIR}/lib/vcpkg/installed/x64-linux/include
  ${CMAKE_SOURCE_DIR}/lib/vcpkg/installed/arm64-osx/include
)

target_link_directories(ChaosCaster PRIVATE
#   ${CMAKE_SOURCE_DIR}/lib/vcpkg/installed/x64-linux/lib
  ${CMAKE_SOURCE_DIR}/lib/vcpkg/installed/arm64-osx/lib
)

target_link_libraries(ChaosCaster
  PRIVATE
    Boost::filesystem
    Boost::lockfree
    avformat
    avcodec
    avutil
    swscale
    swresample
    spdlog::spdlog
    nlohmann_json::nlohmann_json
	concurrentqueue::concurrentqueue
	fmt::fmt
)