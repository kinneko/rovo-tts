idf_component_register(SRCS "rovo_tts.c" INCLUDE_DIRS "include")
target_compile_options(${COMPONENT_LIB} PRIVATE -O2 -Wno-missing-field-initializers)
