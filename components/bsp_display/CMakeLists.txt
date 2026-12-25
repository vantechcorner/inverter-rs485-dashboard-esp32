# Header-only contract. Each board BSP implements the symbols.
idf_component_register(
    INCLUDE_DIRS "include"
    REQUIRES lvgl
)
