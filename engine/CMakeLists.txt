file(GLOB su_engine "${CMAKE_CURRENT_LIST_DIR}/src/*.c")
idf_component_register(
    SRCS ${su_engine}
    INCLUDE_DIRS "include" "src"
    REQUIRES esp_common esp_hw_support
)
