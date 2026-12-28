# GUI tests drive the real widgets. Separate target and ctest label: they need a
# display, a session bus and an audio sink, so the plain unit run neither builds
# nor executes them.
add_custom_target(build_gui_tests)

function(musik_add_gui_test name)
  musik_test_target(${name})
  target_compile_definitions(${name} PRIVATE
    AUDIO_FIXTURES_DIR="${CMAKE_SOURCE_DIR}/tests/fixtures/replaygain")
  add_dependencies(build_gui_tests ${name})
  add_test(NAME ${name} COMMAND ${name})
  set_tests_properties(${name} PROPERTIES
    LABELS gui
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endfunction()

musik_add_gui_test(tst_mainwindow)
musik_add_gui_test(tst_playlists)
musik_add_gui_test(tst_playlisttracks)
musik_add_gui_test(tst_library)
musik_add_gui_test(tst_fileopen)

# The only way to exercise the hand-off in main.cpp is to run the real binary.
musik_add_gui_test(tst_singleinstance)
add_dependencies(tst_singleinstance ${CMAKE_PROJECT_NAME})
target_compile_definitions(tst_singleinstance PRIVATE
  MUSIK_BINARY="$<TARGET_FILE:${CMAKE_PROJECT_NAME}>")

musik_add_gui_test(tst_shortcutseditor)
musik_add_gui_test(tst_tageditor)
musik_add_gui_test(tst_settingsdialog)
musik_add_gui_test(tst_trackinfo)
musik_add_gui_test(tst_playbackcontroller)
if(APPLE)
  # The Darwin QMediaPlayer backend needs the Cocoa event loop for playback notifications.
  set_tests_properties(tst_playbackcontroller PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=cocoa")
  if(NOT ENABLE_GAPLESS)
    set_tests_properties(tst_mainwindow PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=cocoa")
  endif()
endif()
if(ENABLE_GAPLESS)
  musik_add_gui_test(tst_gaplesstrackend)
endif()
musik_add_gui_test(tst_devicesmenu)
musik_add_gui_test(tst_smalldialogs)
