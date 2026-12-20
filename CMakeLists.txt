# Current cores discover src/ and conf/ automatically. Keep the legacy loader for older cores only.
if(COMMAND GetModuleSourceList)
  return()
endif()

AC_ADD_SCRIPT("${CMAKE_CURRENT_LIST_DIR}/src")

AC_ADD_SCRIPT_LOADER("mod_level_your_alt" "${CMAKE_CURRENT_LIST_DIR}/src/loader.h")

CU_SET_PATH("CMAKE_CONFIG_OUTPUT_DIR" "${CMAKE_CURRENT_LIST_DIR}/conf")

CU_ADD_HOOK(AFTER_WORLDSERVER_CMAKE "${CMAKE_CURRENT_LIST_DIR}/conf/level_your_alt.conf.dist")
