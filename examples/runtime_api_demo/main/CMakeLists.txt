idf_component_register(SRCS "main.c" "runtime_demo.c"
    REQUIRES OneStar pal_esp32 freertos)
target_compile_options(${COMPONENT_LIB} PRIVATE -Wall -Wextra)
