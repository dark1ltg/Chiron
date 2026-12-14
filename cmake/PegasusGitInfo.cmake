# Release builds and the source archive show the VERSION file. A git describe
# is only the fallback when that file is missing.
set(PEGASUS_GIT_REVISION "")
if(EXISTS "${PROJECT_SOURCE_DIR}/VERSION")
    file(READ "${PROJECT_SOURCE_DIR}/VERSION" PEGASUS_GIT_REVISION)
    string(STRIP "${PEGASUS_GIT_REVISION}" PEGASUS_GIT_REVISION)
endif()
if(PEGASUS_GIT_REVISION STREQUAL "")
    execute_process(COMMAND
        git
        --git-dir "${PROJECT_SOURCE_DIR}/.git"
        --work-tree "${PROJECT_SOURCE_DIR}"
        describe
        --always
        --dirty
        OUTPUT_STRIP_TRAILING_WHITESPACE
        OUTPUT_VARIABLE PEGASUS_GIT_REVISION
    )
endif()

execute_process(COMMAND
    git
    --git-dir "${PROJECT_SOURCE_DIR}/.git"
    --work-tree "${PROJECT_SOURCE_DIR}"
    log -1
    --format=%cd
    --date=short
    OUTPUT_STRIP_TRAILING_WHITESPACE
    OUTPUT_VARIABLE PEGASUS_GIT_DATE
)

execute_process(COMMAND
    git
    --git-dir "${PROJECT_SOURCE_DIR}/.git"
    --work-tree "${PROJECT_SOURCE_DIR}"
    rev-list
    --count HEAD
    OUTPUT_STRIP_TRAILING_WHITESPACE
    OUTPUT_VARIABLE PEGASUS_GIT_COMMIT_CNT
)
