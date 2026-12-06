idf_component_register(
    SRCS pal_esp32.c
    INCLUDE_DIRS .
    PRIV_INCLUDE_DIRS ../common
    REQUIRES OneStar fatfs wear_levelling esp_timer esp_adc)
if(NOT CMAKE_BUILD_EARLY_EXPANSION)
    idf_component_get_property(onestar_lib OneStar COMPONENT_LIB)
    target_include_directories(${COMPONENT_LIB} PRIVATE
        "$<TARGET_PROPERTY:${onestar_lib},INCLUDE_DIRECTORIES>")
endif()
