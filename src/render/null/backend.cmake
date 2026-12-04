# src/render/null/backend.cmake -- the null renderer backend (BANISHED_RENDER_BACKEND=null).
#
# Included by the top-level CMakeLists.txt from src/render/${BANISHED_RENDER_BACKEND}/backend.cmake,
# before the targets exist. The contract (src/render/common/README.md):
#   RENDER_SRCS              the backend's own sources
#   RENDER_BACKEND_INCLUDES  the backend's include directories
#   RENDER_BACKEND_READY     ON when OpenBA can be configured with this backend on this host
#
# No graphics API at all, so it is ready on every host: the PS Vita's default until a GPU backend
# runs there (docs/PORTING_VITA_DESIGN.md §6.4, task V2-16), and on Linux the check that the whole
# game builds and boots with no GPU (src/render/null/README.md). One backend per exe: it is not part
# of the dual Windows build.

file(GLOB RENDER_SRCS CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/src/render/null/*.cpp)
set(RENDER_BACKEND_INCLUDES ${CMAKE_SOURCE_DIR}/src/render/null)
set(RENDER_BACKEND_READY ON)
set(RENDER_BACKEND_LINK_LIBRARIES)
