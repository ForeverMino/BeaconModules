cmake_minimum_required(VERSION 3.16)

project(BeaconModules VERSION 0.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Qt6 REQUIRED COMPONENTS Quick Sql Multimedia)

qt_standard_project_setup(REQUIRES 6.10)

# Content of downloaded design from Figma to Qt or similar
if (EXISTS "${CMAKE_CURRENT_LIST_DIR}/importedcontent/CMakeLists.txt")
    add_subdirectory(${CMAKE_CURRENT_LIST_DIR}/importedcontent)
endif()

qt_add_executable(appBeaconModules
    main.cpp
)

qt_add_qml_module(appBeaconModules
    URI BeaconModules
    QML_FILES
        Main.qml
        qml/Notes/NotesView.qml
        qml/Notes/NoteBlockEditor.qml
        qml/Notes/VoiceNotePlayerCard.qml
        qml/Notes/VideoPlayerModal.qml
        qml/Tasks/TasksView.qml
        qml/Tasks/FocusView.qml
        qml/Tasks/FocusAnalyticsView.qml
        qml/components/BButton.qml
        qml/components/BCard.qml
        qml/components/BExpandableList.qml
        qml/components/BPage.qml
        qml/components/BQuickSwitcher.qml
        qml/components/BScrollBar.qml
        qml/components/BSmoothCaret.qml
        qml/components/BTextInput.qml
        qml/components/BIcon.qml
        qml/components/BIconButton.qml
    SOURCES
        src/modules/notes/notemanager.h
        src/modules/notes/notemanager.cpp
        src/modules/notes/notelistmodel.h
        src/modules/notes/notelistmodel.cpp
        src/modules/notes/notebooklistmodel.h
        src/modules/notes/notebooklistmodel.cpp
        src/modules/notes/notefilterproxymodel.h
        src/modules/notes/notefilterproxymodel.cpp
        src/modules/notes/noteeditorhelper.h
        src/modules/notes/noteeditorhelper.cpp
        src/modules/notes/noterepository.h
        src/modules/notes/noterepository.cpp
        src/modules/notes/notetypes.h
        src/modules/notes/attachmentlistmodel.h
        src/modules/notes/attachmentlistmodel.cpp
        src/core/Theme.h
        src/core/Theme.cpp
        src/core/Palettes.h
        src/modules/notes/thumbnailgenerator.h
        src/modules/notes/thumbnailgenerator.cpp
        src/modules/notes/voicenotecontroller.h
        src/modules/notes/voicenotecontroller.cpp
        src/core/databasemanager.h src/core/databasemanager.cpp
        src/core/debouncedsaver.h
        src/core/debouncedsaver.cpp
        src/modules/tasks/tasktypes.h
        src/modules/tasks/taskrepository.h
        src/modules/tasks/taskrepository.cpp
        src/modules/tasks/projectlistmodel.h
        src/modules/tasks/projectlistmodel.cpp
        src/modules/tasks/subtasklistmodel.h
        src/modules/tasks/subtasklistmodel.cpp
        src/modules/tasks/tasklistmodel.h
        src/modules/tasks/tasklistmodel.cpp
        src/modules/tasks/taskfilterproxymodel.h
        src/modules/tasks/taskfilterproxymodel.cpp
        src/modules/tasks/taskparser.h
        src/modules/tasks/taskparser.cpp
        src/modules/tasks/taskmanager.h
        src/modules/tasks/taskmanager.cpp
)

# Qt for iOS sets MACOSX_BUNDLE_GUI_IDENTIFIER automatically since Qt 6.1.
# If you are developing for iOS or macOS you should consider setting an
# explicit, fixed bundle identifier manually though.
set_target_properties(appBeaconModules PROPERTIES
#    MACOSX_BUNDLE_GUI_IDENTIFIER com.example.appBeaconModules
    MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION}
    MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION_MAJOR}.${PROJECT_VERSION_MINOR}
    MACOSX_BUNDLE TRUE
    WIN32_EXECUTABLE TRUE
)

target_link_libraries(appBeaconModules
    PRIVATE Qt6::Quick Qt6::Sql Qt6::Multimedia)


find_package(Qt6 QUIET COMPONENTS Pdf)
if(Qt6Pdf_FOUND)
    target_link_libraries(appBeaconModules PRIVATE Qt6::Pdf)
    target_compile_definitions(appBeaconModules PRIVATE BEACON_HAS_QTPDF)
endif()

target_include_directories(appBeaconModules PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/src/modules
    ${CMAKE_CURRENT_SOURCE_DIR}/src/modules/notes
    ${CMAKE_CURRENT_SOURCE_DIR}/src/modules/tasks
    ${CMAKE_CURRENT_SOURCE_DIR}/src/core
    ${CMAKE_CURRENT_SOURCE_DIR}/qml/components
)

install(TARGETS appBeaconModules
    BUNDLE DESTINATION .
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)

target_compile_options(appBeaconModules PRIVATE
    -Wall
    -Wextra
    -Wpedantic
    -Wshadow
    -Wnon-virtual-dtor
)

if(CMAKE_BUILD_TYPE STREQUAL "Debug")
    target_compile_options(appBeaconModules PRIVATE -fsanitize=address,undefined)
    target_link_options(appBeaconModules PRIVATE -fsanitize=address,undefined)
endif()
