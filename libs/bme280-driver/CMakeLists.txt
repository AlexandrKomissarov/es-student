# libs/bme280-driver/CMakeLists.txt
add_library(bme280 STATIC bme280-driver.c)
target_include_directories(bme280 PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})