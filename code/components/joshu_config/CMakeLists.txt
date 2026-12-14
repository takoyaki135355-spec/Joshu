# Header-only component exposing the project-level include/ directory to every
# component that needs build-time constants (joshu/app_config.h, version.h).
idf_component_register(
    INCLUDE_DIRS "${CMAKE_CURRENT_LIST_DIR}/../../include"
)
