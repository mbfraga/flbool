# Only used to build the Python package, see pyproject.toml

# Wheels cannot contain symbolic links, so there is only one file, without a
# version. The package loads it by its path.
set_property(TARGET flbool PROPERTY VERSION)
set_property(TARGET flbool PROPERTY SOVERSION)

install(TARGETS flbool
    LIBRARY DESTINATION flbool COMPONENT python
    RUNTIME DESTINATION flbool COMPONENT python
    ARCHIVE DESTINATION lib COMPONENT python_unused
)
