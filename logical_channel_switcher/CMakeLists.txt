cmake_minimum_required(VERSION 3.8)
project(logical_channel_switcher)

if(CMAKE_COMPILER_IS_GNUCXX OR CMAKE_CXX_COMPILER_ID MATCHES "Clang")
  add_compile_options(-Wall -Wextra -Wpedantic)
endif()

set(dependencies
  rclcpp
  std_msgs
  yaml-cpp
)

foreach(dep ${dependencies})
  find_package(${dep} REQUIRED)
endforeach()

add_library(${PROJECT_NAME}_lib
  src/route_config.cpp
  src/logical_channel_switcher.cpp
)

target_include_directories(${PROJECT_NAME}_lib PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
  $<INSTALL_INTERFACE:include>
)

target_compile_features(${PROJECT_NAME}_lib PUBLIC cxx_std_17)
ament_target_dependencies(${PROJECT_NAME}_lib ${dependencies})
target_link_libraries(${PROJECT_NAME}_lib yaml-cpp)

add_executable(channel_switcher
  src/channel_switcher_main.cpp
)

target_compile_features(channel_switcher PUBLIC cxx_std_17)
target_link_libraries(channel_switcher ${PROJECT_NAME}_lib)
ament_target_dependencies(channel_switcher ${dependencies})

install(TARGETS ${PROJECT_NAME}_lib channel_switcher
  ARCHIVE DESTINATION lib
  LIBRARY DESTINATION lib
  RUNTIME DESTINATION lib/${PROJECT_NAME}
)

install(DIRECTORY include/
  DESTINATION include
)

install(DIRECTORY config launch
  DESTINATION share/${PROJECT_NAME}
)

if(BUILD_TESTING)
  find_package(ament_cmake_gtest REQUIRED)

  ament_add_gtest(test_route_config test/test_route_config.cpp)
  target_compile_definitions(test_route_config PRIVATE
    LOGICAL_CHANNEL_SWITCHER_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}"
  )
  target_link_libraries(test_route_config ${PROJECT_NAME}_lib)
  ament_target_dependencies(test_route_config ${dependencies})
endif()

ament_export_include_directories(include)
ament_export_dependencies(${dependencies})
ament_export_libraries(${PROJECT_NAME}_lib)
ament_package()
