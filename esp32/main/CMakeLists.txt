idf_component_register(
    SRCS "main.c" "net.c" "ui.c" "js.c" "pic.c" "crash.c" "cache.c" "screen.c" "card.c"
    INCLUDE_DIRS "."
    WHOLE_ARCHIVE
    )

idf_component_get_property(lvgl_lib lvgl__lvgl COMPONENT_LIB)
target_compile_options(${lvgl_lib} PRIVATE -Wno-format)

# the place of a crash is kept across the restart: our handler runs first, then the usual one
target_link_libraries(${COMPONENT_LIB} INTERFACE "-Wl,--wrap=esp_panic_handler")
