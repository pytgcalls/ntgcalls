GetProperty("version.clang" CLANG_VERSION)
if ((LINUX_x86_64 AND NOT LINUX_MUSL) OR MACOS_ARM64 OR WINDOWS_x86_64 OR ANDROID_ABI)
    set(CLANG_DIR ${DEPS_DIR}/clang)
    set(CLANG_LIB_DIR ${CLANG_DIR}/lib)
    set(CLANG_BIN_DIR ${CLANG_DIR}/bin)
    set(CLANG_UPDATE ${CLANG_DIR}/update.py)
    set(CLANG_API_DIR ${CLANG_DIR}/result.xml)

    if (MACOS_ARM64)
        set(CLANG_OS_PREFIX Mac_arm64)
    elseif (WINDOWS_x86_64)
        set(CLANG_OS_PREFIX Win)
    elseif (LINUX_x86_64 OR ANDROID)
        set(CLANG_OS_PREFIX Linux_x64)
    endif ()

    if (NOT EXISTS ${CLANG_UPDATE} AND NOT EXISTS ${CLANG_BIN_DIR})
        GitFile(
            URL https://chromium.googlesource.com/chromium/src/tools/+/refs/heads/main/clang/scripts/update.py
            DIRECTORY ${CLANG_UPDATE}
        )
        set(URL_BASE "https://commondatastorage.googleapis.com/chromium-browser-clang/?delimiter=/&prefix=${CLANG_OS_PREFIX}/")
        set(URL_TMP ${URL_BASE})
        set(BEST_GENERATION 0)
        set(CLANG_REVISION)
        set(CLANG_SUB_REVISION)

        while (1)
            foreach (ATTEMPT RANGE 1 5)
                file(DOWNLOAD ${URL_TMP} ${CLANG_API_DIR} STATUS CLANG_API_STATUS)
                list(GET CLANG_API_STATUS 0 CLANG_API_CODE)
                if (CLANG_API_CODE EQUAL 0)
                    break()
                endif ()
                execute_process(COMMAND ${CMAKE_COMMAND} -E sleep ${ATTEMPT})
            endforeach ()
            if (NOT CLANG_API_CODE EQUAL 0)
                file(REMOVE ${CLANG_UPDATE})
                message(FATAL_ERROR "Failed to list the Clang builds: ${CLANG_API_STATUS}")
            endif ()
            file(READ ${CLANG_API_DIR} CLANG_API_CONTENT)
            PythonFindAllRegex(
                REGEX "<Key>${CLANG_OS_PREFIX}/clang-(llvmorg-([0-9]+)-[\\w\-]+?)-([0-9]+)\.(tgz|tar\.xz)</Key><Generation>([0-9]+)</Generation>"
                STRING "${CLANG_API_CONTENT}"
                VERSIONS
            )
            list(LENGTH VERSIONS num_results)
            math(EXPR VERSIONS_COUNT "${num_results} / 5 - 1")
            if (num_results GREATER 0)
                foreach (x RANGE 0 ${VERSIONS_COUNT})
                    math(EXPR IDX "${x} * 5")
                    set(CLANG_INFO)
                    foreach (y RANGE 4)
                        math(EXPR NEW_IDX "${IDX} + ${y}")
                        list(GET VERSIONS ${NEW_IDX} TMP_VAR)
                        list(APPEND CLANG_INFO ${TMP_VAR})
                    endforeach ()
                    list(GET CLANG_INFO 0 FOUND_CLANG_REVISION)
                    list(GET CLANG_INFO 1 FOUND_CLANG_VERSION)
                    list(GET CLANG_INFO 2 FOUND_CLANG_SUB_REVISION)
                    list(GET CLANG_INFO 4 GENERATION)
                    if ("${GENERATION}" GREATER "${BEST_GENERATION}" AND "${FOUND_CLANG_VERSION}" STREQUAL "${CLANG_VERSION}")
                        set(BEST_GENERATION ${GENERATION})
                        set(CLANG_REVISION ${FOUND_CLANG_REVISION})
                        set(CLANG_SUB_REVISION ${FOUND_CLANG_SUB_REVISION})
                    endif ()
                endforeach ()
            endif ()
            PythonFindAllRegex(
                REGEX "<NextMarker>(.*?)</NextMarker>"
                STRING "${CLANG_API_CONTENT}"
                NEXT_MARKER
            )
            if (NEXT_MARKER)
                set(URL_TMP "${URL_BASE}&marker=${NEXT_MARKER}")
            else ()
                break()
            endif ()
        endwhile ()
        file(REMOVE ${CLANG_API_DIR})
        if (NOT CLANG_REVISION OR NOT CLANG_SUB_REVISION)
            file(REMOVE ${CLANG_UPDATE})
            message(FATAL_ERROR "No Clang ${CLANG_VERSION} build found for ${CLANG_OS_PREFIX}")
        endif ()
        file(READ ${CLANG_UPDATE} FILE_CONTENT)
        PythonFindAllRegex(
            REGEX "CLANG_REVISION = '.*?'"
            STRING ${FILE_CONTENT}
            OLD_CLANG_REVISION
        )
        string(REPLACE ${OLD_CLANG_REVISION} "CLANG_REVISION = '${CLANG_REVISION}'" FILE_CONTENT ${FILE_CONTENT})
        PythonFindAllRegex(
            REGEX "CLANG_SUB_REVISION = [0-9]+"
            STRING ${FILE_CONTENT}
            OLD_CLANG_SUB_REVISION
        )
        string(REPLACE ${OLD_CLANG_SUB_REVISION} "CLANG_SUB_REVISION = ${CLANG_SUB_REVISION}" FILE_CONTENT ${FILE_CONTENT})
        PythonFindAllRegex(
            REGEX "RELEASE_VERSION = '[0-9]+'"
            STRING ${FILE_CONTENT}
            OLD_CLANG_RELEASE
        )
        string(REPLACE ${OLD_CLANG_RELEASE} "RELEASE_VERSION = '${CLANG_VERSION}'" FILE_CONTENT ${FILE_CONTENT})

        file(WRITE ${CLANG_UPDATE} ${FILE_CONTENT})
    endif ()

    if (NOT EXISTS ${CLANG_BIN_DIR})
        execute_process(
            COMMAND ${Python_EXECUTABLE} ${CLANG_UPDATE} --output-dir ${CLANG_DIR}
        )
    endif ()
    if (NOT JUST_INSTALL_CLANG AND WINDOWS_x86_64)
        set(CMAKE_C_COMPILER "${CLANG_BIN_DIR}/clang-cl.exe")
        set(CMAKE_CXX_COMPILER "${CLANG_BIN_DIR}/clang-cl.exe")
        set(CMAKE_LINKER "${CLANG_BIN_DIR}/lld-link.exe")
    elseif (NOT JUST_INSTALL_CLANG)
        set(CMAKE_AR "${CLANG_BIN_DIR}/llvm-ar")
        if (MACOS_ARM64)
            set(CMAKE_STRIP /usr/bin/strip)
        else ()
            set(CMAKE_STRIP "${CLANG_BIN_DIR}/llvm-strip")
        endif ()
        set(CMAKE_C_COMPILER "${CLANG_BIN_DIR}/clang")
        set(CMAKE_CXX_COMPILER "${CLANG_BIN_DIR}/clang++")
    endif ()
elseif (LINUX_ARM64 OR LINUX_MUSL)
    find_program(CMAKE_C_COMPILER NAMES clang-${CLANG_VERSION} clang)
    find_program(CMAKE_CXX_COMPILER NAMES clang++-${CLANG_VERSION} clang++)
    find_program(CMAKE_AR NAMES llvm-ar-${CLANG_VERSION} llvm-ar)
    find_program(CMAKE_STRIP NAMES llvm-strip-${CLANG_VERSION} llvm-strip)
endif ()
