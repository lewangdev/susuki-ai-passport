# Components are read once in script mode before the build knows SU_GAME, so only use it when it is there.
idf_build_get_property(su_game SU_GAME)
idf_build_get_property(su_perf SU_PERF)
idf_build_get_property(su_demo SU_DEMO)
idf_build_get_property(su_pack_dir SU_PACK_DIR)
get_filename_component(su_root "${CMAKE_CURRENT_LIST_DIR}/../../.." ABSOLUTE)
file(GLOB su_sources "${su_root}/games/${su_game}/*.c")
set(su_pack "${su_root}/${su_pack_dir}")
set(su_main "main.c" "fast_flash.c")
if(su_perf)
    set(su_main "perf.c")
endif()
idf_component_register(
    SRCS ${su_main} "pack.S" ${su_sources}
    INCLUDE_DIRS "." "${su_pack}"
    REQUIRES engine bsp esp_lcd esp_timer esp_hw_support esp_system nvs_flash
)
set_source_files_properties("${CMAKE_CURRENT_LIST_DIR}/pack.S" PROPERTIES
    COMPILE_DEFINITIONS "SU_PACK=\"${su_pack}/pack.bin\"" OBJECT_DEPENDS "${su_pack}/pack.bin")
if(su_demo)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE SU_DEMO=1)
endif()
