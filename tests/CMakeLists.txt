find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Test)

add_custom_target(build_tests)

# Every test links the whole app object library, so it inherits the app/ include
# dir, the feature defines and every 3rdparty dependency from musik_lib. Paired
# with musik_lib's -ffunction-sections, this drops what a given test never calls
# instead of giving each binary a full copy of the app.
function(musik_test_target name)
  add_executable(${name} ${name}.cpp)
  target_link_libraries(${name} PRIVATE ${MUSIK_LIB} Qt${QT_VERSION_MAJOR}::Test)
  if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    if(APPLE)
      target_link_options(${name} PRIVATE -Wl,-dead_strip)
    else()
      target_link_options(${name} PRIVATE -Wl,--gc-sections)
    endif()
  endif()
endfunction()

function(musik_add_test name)
  musik_test_target(${name})
  add_dependencies(build_tests ${name})
  add_test(NAME ${name} COMMAND ${name})
  set_tests_properties(${name} PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endfunction()

musik_add_test(tst_playerstate)
musik_add_test(tst_randomtrail)
musik_add_test(tst_rnjesus)
musik_add_test(tst_lrcparser)
musik_add_test(tst_lyricstextmatch)
musik_add_test(tst_streammetadata)
musik_add_test(tst_stream)
musik_add_test(tst_configvalue)
musik_add_test(tst_radioitem)
musik_add_test(tst_crashreport)
musik_add_test(tst_waveformpeaks)
musik_add_test(tst_eqbiquad)
musik_add_test(tst_replaygaingain)
musik_add_test(tst_sysinfo)
musik_add_test(tst_providerchain)
musik_add_test(tst_providerchainshortcuts)
musik_add_test(tst_coverproviderchain)
musik_add_test(tst_coveralbummatch)
musik_add_test(tst_foldercover)
musik_add_test(tst_coveronlinecache)
musik_add_test(tst_lyricscache)
musik_add_test(tst_radiocatalog)
musik_add_test(tst_radioresolver)
musik_add_test(tst_icecaststatus)
musik_add_test(tst_track)
musik_add_test(tst_pendingnext)
musik_add_test(tst_sorter)
musik_add_test(tst_playlist)
musik_add_test(tst_columnsconfig)
musik_add_test(tst_configstorage)
musik_add_test(tst_globalconfig)
musik_add_test(tst_localconfig)
musik_add_test(tst_shortcuts)
musik_add_test(tst_fileparser)
musik_add_test(tst_cueparser)
musik_add_test(tst_loader)
musik_add_test(tst_backgroundtasks)
musik_add_test(tst_cli)
musik_add_test(tst_dropdirs)
musik_add_test(tst_tracksmimedata)
musik_add_test(tst_radiolibrary)
musik_add_test(tst_sortpresets)
musik_add_test(tst_ipcinstance)
musik_add_test(tst_playbacklogmodel)
musik_add_test(tst_modusoperandi)
musik_add_test(tst_playlistuimodel)
musik_add_test(tst_playlistsuimodel)
musik_add_test(tst_playlistproxyfilter)
musik_add_test(tst_playlistsproxyfilter)
musik_add_test(tst_directoryproxy)
musik_add_test(tst_radiomodel)
musik_add_test(tst_dispatch)
musik_add_test(tst_statusbarlabel)

musik_add_test(tst_covers)
target_compile_definitions(tst_covers PRIVATE
  AUDIO_FIXTURES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures/replaygain")

musik_add_test(tst_cueparser_fixtures)
target_compile_definitions(tst_cueparser_fixtures PRIVATE
  CUE_FIXTURES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures/cue")

# Guards the shipped station list. Reads the source json directly, so no qrc.
musik_add_test(tst_radiocatalogresource)
target_compile_definitions(tst_radiocatalogresource PRIVATE
  RADIO_STATIONS_JSON="${CMAKE_SOURCE_DIR}/app/resources/radio/radio.json")

if(ENABLE_UPDATE_CHECK)
  musik_add_test(tst_updatechecker)
endif()

# MPD data classes — defaults and the nullptr update guard, no server needed.
# Everything that needs a live mpd lives in tests/mpd (ctest label "mpd").
if(ENABLE_MPD_SUPPORT)
  musik_add_test(tst_treeitem)
  musik_add_test(tst_mpdentity)
  musik_add_test(tst_mpdoutput)
  musik_add_test(tst_mpdstatus)
  musik_add_test(tst_mpdsong)
endif()

if(QT_VERSION_MAJOR GREATER_EQUAL 6)
  musik_add_test(tst_dynamicrange)
  musik_add_test(tst_drlogformat)
  musik_add_test(tst_drscanner)

  musik_add_test(tst_nativeformat)
  target_compile_definitions(tst_nativeformat PRIVATE
    AUDIO_FIXTURES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures/replaygain")
endif()

if(ENABLE_GAPLESS)
  musik_add_test(tst_pcmcache)
  musik_add_test(tst_gaplesstimeline)
  musik_add_test(tst_crossfade)
  musik_add_test(tst_loudnesstrace)
  musik_add_test(tst_equalizer)
  musik_add_test(tst_autoeqimport)
  musik_add_test(tst_eqexport)
  musik_add_test(tst_replaygainstore)
  musik_add_test(tst_replaygainanalyzer)
  musik_add_test(tst_replaygainjobcodec)
  musik_add_test(tst_replaygainscanner)
  musik_add_test(tst_replaygainmanager)
  musik_add_test(tst_scanworkerargs)

  musik_add_test(tst_waveformanalyzer)
  target_compile_definitions(tst_waveformanalyzer PRIVATE
    AUDIO_FIXTURES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures/replaygain")

  musik_add_test(tst_replaygaintags)
  target_compile_definitions(tst_replaygaintags PRIVATE
    RG_FIXTURES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures/replaygain")
endif()

add_subdirectory(gui)

if(ENABLE_MPD_SUPPORT)
  add_subdirectory(mpd)
endif()
