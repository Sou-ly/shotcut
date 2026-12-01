# Oneshot build settings, included from src/CMakeLists.txt (one line upstream).
#
#   ONESHOT_ENV       local | staging | prod: which Oneshot server the app talks to by default,
#                     and whether developer tools (Claude Code agent, test hooks) are built in.
#   ONESHOT_API_URL   override the server URL (default: the one for ONESHOT_ENV).
#   ONESHOT_VERSION   default: oneshot/VERSION (managed by release-please), plus the git commit
#                     for non-release builds.
# The presets in oneshot/CMakePresets.json set these; see oneshot/README.md, "Builds".

set(ONESHOT_ENV "local" CACHE STRING "Oneshot environment: local, staging or prod")
set_property(CACHE ONESHOT_ENV PROPERTY STRINGS local staging prod)
if(NOT ONESHOT_ENV MATCHES "^(local|staging|prod)$")
  message(FATAL_ERROR "ONESHOT_ENV must be local, staging or prod (got '${ONESHOT_ENV}')")
endif()

# Cloud Run URLs; a custom domain (api.<domain>) replaces the prod one when there is one.
set(_oneshot_url_local   "http://localhost:8080/v1")
set(_oneshot_url_staging "https://oneshot-api-131113101530.asia-northeast1.run.app/v1")
set(_oneshot_url_prod    "https://oneshot-api-490071473200.asia-northeast1.run.app/v1")
if(NOT ONESHOT_API_URL)
  set(ONESHOT_API_URL "${_oneshot_url_${ONESHOT_ENV}}")
endif()

if(NOT ONESHOT_VERSION)
  file(STRINGS "${CMAKE_SOURCE_DIR}/oneshot/VERSION" ONESHOT_VERSION LIMIT_COUNT 1)
  if(NOT ONESHOT_ENV STREQUAL "prod")
    execute_process(COMMAND git rev-parse --short=10 HEAD WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
                    OUTPUT_VARIABLE _oneshot_sha OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
    if(_oneshot_sha)
      set(ONESHOT_VERSION "${ONESHOT_VERSION}-${ONESHOT_ENV}+${_oneshot_sha}")
    endif()
  endif()
endif()

target_compile_definitions(shotcut PRIVATE
  ONESHOT_ENV="${ONESHOT_ENV}"
  ONESHOT_DEFAULT_API_URL="${ONESHOT_API_URL}"
  ONESHOT_VERSION="${ONESHOT_VERSION}")
if(NOT ONESHOT_ENV STREQUAL "prod")
  target_compile_definitions(shotcut PRIVATE ONESHOT_DEV_TOOLS)
endif()
# For the packaging scripts.
file(WRITE "${CMAKE_BINARY_DIR}/oneshot-version.txt" "${ONESHOT_VERSION}\n")
message(STATUS "Oneshot ${ONESHOT_VERSION} · ${ONESHOT_ENV} · ${ONESHOT_API_URL}")
