# Local additions to TeXstudio. The top-level CMakeLists.txt only needs
# add_subdirectory(src/plugin); every file of the plugin is listed here.
set(SOURCE_FILES ${SOURCE_FILES}
    ${CMAKE_CURRENT_SOURCE_DIR}/plugin.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/autoreload.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/buildonsave.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/rootfinder.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/pdfviewer.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/pdfname.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/linemarker.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/sentences.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/pdfjump.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/openfolder.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/quickopen.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/filespanel.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/shortcuts.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/vim/viminputbinding.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/vim/vimregisters.cpp
	CACHE INTERNAL "Source files" FORCE
)

set(HEADER_FILES ${HEADER_FILES}
    ${CMAKE_CURRENT_SOURCE_DIR}/plugin.h
    ${CMAKE_CURRENT_SOURCE_DIR}/autoreload.h
    ${CMAKE_CURRENT_SOURCE_DIR}/buildonsave.h
    ${CMAKE_CURRENT_SOURCE_DIR}/rootfinder.h
    ${CMAKE_CURRENT_SOURCE_DIR}/pdfviewer.h
    ${CMAKE_CURRENT_SOURCE_DIR}/pdfname.h
    ${CMAKE_CURRENT_SOURCE_DIR}/linemarker.h
    ${CMAKE_CURRENT_SOURCE_DIR}/sentences.h
    ${CMAKE_CURRENT_SOURCE_DIR}/pdfjump.h
    ${CMAKE_CURRENT_SOURCE_DIR}/openfolder.h
    ${CMAKE_CURRENT_SOURCE_DIR}/quickopen.h
    ${CMAKE_CURRENT_SOURCE_DIR}/filespanel.h
    ${CMAKE_CURRENT_SOURCE_DIR}/shortcuts.h
    ${CMAKE_CURRENT_SOURCE_DIR}/vim/viminputbinding.h
    ${CMAKE_CURRENT_SOURCE_DIR}/vim/vimregisters.h
	CACHE INTERNAL "Source files" FORCE
)
