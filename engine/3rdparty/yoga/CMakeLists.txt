# Vendored Facebook Yoga 3.2.2 (MIT). See VENDORED.txt and LICENSE.
# This file builds the C++ sources. It does not use upstream's /WX CMake.

cmake_minimum_required(VERSION 3.20)

add_library(yogacore STATIC
    yoga/YGConfig.cpp
    yoga/YGEnums.cpp
    yoga/YGNode.cpp
    yoga/YGNodeLayout.cpp
    yoga/YGNodeStyle.cpp
    yoga/YGPixelGrid.cpp
    yoga/YGValue.cpp
    yoga/algorithm/AbsoluteLayout.cpp
    yoga/algorithm/Baseline.cpp
    yoga/algorithm/Cache.cpp
    yoga/algorithm/CalculateLayout.cpp
    yoga/algorithm/FlexLine.cpp
    yoga/algorithm/PixelGrid.cpp
    yoga/config/Config.cpp
    yoga/debug/AssertFatal.cpp
    yoga/debug/Log.cpp
    yoga/event/event.cpp
    yoga/node/LayoutResults.cpp
    yoga/node/Node.cpp
)

target_include_directories(yogacore PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_features(yogacore PUBLIC cxx_std_20)
set_target_properties(yogacore PROPERTIES POSITION_INDEPENDENT_CODE ON)

if(MSVC)
    target_compile_options(yogacore PRIVATE /W3 /WX- /EHsc)
    target_compile_definitions(yogacore PRIVATE _CRT_SECURE_NO_WARNINGS)
else()
    target_compile_options(yogacore PRIVATE -Wno-error)
endif()
