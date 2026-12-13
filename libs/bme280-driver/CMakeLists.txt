# libs/bme280-driver/CMakeLists.txt
add_library(bme280_driver STATIC bme280-driver.c)
target_include_directories(bme280_driver PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})