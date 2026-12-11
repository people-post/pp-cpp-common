# pp-cpp-common's pin list: what its tests read, at one release tag each (pp-specs cpp-source-layout CS016). Read only
# with the tests. A build that pinned one of these first keeps its own tag; -D<PREFIX>_GIT_TAG=… overrides one tag,
# -D<PREFIX>_SOURCE_DIR=… one repository's source.

include(PpFetchPin)

#      repo      tag            used by
pp_pin(pp-specs  TAG v1.0.0)    # tests: the extension area's frozen vectors (cmake/PpSpecs.cmake)
