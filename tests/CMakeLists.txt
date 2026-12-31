enable_testing()
qt_add_executable(tests tests.cpp)
target_link_libraries(tests PRIVATE winshellcore winshellcoreplugin Qt6::Test)
add_test(NAME tests COMMAND tests)

# Pictures of a shell without anything on the screens
qt_add_executable(shot shot.cpp ../src/winshell.manifest)
target_link_libraries(shot PRIVATE winshellcore winshellcoreplugin)
