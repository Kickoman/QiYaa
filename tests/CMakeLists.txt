# The API fixtures and expected results come from the spec/ submodule.
set(QIYAA_SPEC_DIR "${PROJECT_SOURCE_DIR}/spec")
if(NOT EXISTS "${QIYAA_SPEC_DIR}/fixtures/yandex")
    message(FATAL_ERROR "spec/ is empty; run: git submodule update --init")
endif()

add_library(qiyaa_test_support STATIC
    support/mock_http_server.cpp support/mock_http_server.h
    support/spec_fixtures.cpp support/spec_fixtures.h)
target_include_directories(qiyaa_test_support PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(qiyaa_test_support PUBLIC Qt6::Core Qt6::Network)
target_compile_definitions(qiyaa_test_support PRIVATE QIYAA_SPEC_DIR="${QIYAA_SPEC_DIR}")
qiyaa_target_defaults(qiyaa_test_support)

# The Yandex models in the neutral JSON of spec/expected/yandex.
add_library(qiyaa_test_yandex STATIC support/yandex_json.cpp support/yandex_json.h)
target_link_libraries(qiyaa_test_yandex PUBLIC qiyaa_test_support qiyaa_yandex)
qiyaa_target_defaults(qiyaa_test_yandex)

# A music source the tests answer by hand, for the Player's own suite and the jam's.
add_library(qiyaa_test_core STATIC
    support/fake_continuation.cpp support/fake_continuation.h
    support/fake_source.cpp support/fake_source.h)
target_link_libraries(qiyaa_test_core PUBLIC qiyaa_test_support qiyaa_core)
qiyaa_target_defaults(qiyaa_test_core)

# A fake Spotify access point (the server side of the handshake and its packets), alone or over TCP.
add_library(qiyaa_test_spotify STATIC support/fake_access_point.cpp support/fake_access_point.h)
target_link_libraries(qiyaa_test_spotify PUBLIC qiyaa_test_support qiyaa_spotify_protocol)
qiyaa_target_defaults(qiyaa_test_spotify)

# The Spotify client against MockHttpServer and a fake access point, logged in as "owner".
add_library(qiyaa_test_spotify_client STATIC support/spotify_stack.cpp support/spotify_stack.h)
target_link_libraries(qiyaa_test_spotify_client PUBLIC qiyaa_test_spotify qiyaa_spotify_client Qt6::Test)
qiyaa_target_defaults(qiyaa_test_spotify_client)

# qiyaa_add_test(<name> <modules...>): <name>.cpp linked with qiyaa_<module> for each module.
function(qiyaa_add_test name)
    qt_add_executable(${name} ${name}.cpp)
    list(TRANSFORM ARGN PREPEND qiyaa_ OUTPUT_VARIABLE modules)
    target_link_libraries(${name} PRIVATE ${modules} qiyaa_test_support Qt6::Test)
    qiyaa_target_defaults(${name})
    add_test(NAME ${name} COMMAND ${name})
    # Tests need no display, and no sound card: miniaudio's Null output runs
    # in real time like a device but doesn't depend on the machine's audio
    # (the macOS runner has Core Audio, and its timing in the VM is unreliable).
    set_tests_properties(${name} PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QIYAA_AUDIO_BACKEND=null")
endfunction()

qiyaa_add_test(snap_test ui)
qiyaa_add_test(line_edit_test ui)
qiyaa_add_test(gen_window_test skins ui)
qiyaa_add_test(lyrics_window_test audio core skins ui)
qiyaa_add_test(search_window_test app audio core skins ui)
target_compile_definitions(search_window_test PRIVATE QIYAA_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/data")
target_link_libraries(lyrics_window_test PRIVATE qiyaa_test_core)
target_compile_definitions(lyrics_window_test PRIVATE QIYAA_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/data")
qiyaa_add_test(region_test skins)
qiyaa_add_test(yandex_test yandex)
target_link_libraries(yandex_test PRIVATE qiyaa_test_yandex)
qiyaa_add_test(yandex_source_test core sources_yandex yandex)
target_link_libraries(yandex_source_test PRIVATE qiyaa_test_yandex)
qiyaa_add_test(local_tags_test core sources_local)
target_link_libraries(local_tags_test PRIVATE TagLib::tag)
target_compile_definitions(local_tags_test PRIVATE QIYAA_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/data")
qiyaa_add_test(local_source_test audio core integrations sources_local)
target_link_libraries(local_source_test PRIVATE TagLib::tag)
target_compile_definitions(local_source_test PRIVATE QIYAA_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/data")
qiyaa_add_test(skin_test skins)
target_link_libraries(skin_test PRIVATE qiyaa_miniz)
qiyaa_add_test(audio_test audio core)
target_compile_definitions(audio_test PRIVATE QIYAA_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/data")
qiyaa_add_test(spotify_protocol_test spotify_protocol)
qiyaa_add_test(spotify_access_point_test spotify_protocol)
target_link_libraries(spotify_access_point_test PRIVATE qiyaa_test_spotify)
qiyaa_add_test(spotify_client_test spotify_client)
target_link_libraries(spotify_client_test PRIVATE qiyaa_test_spotify_client)
qiyaa_add_test(spotify_source_test core sources_spotify)
target_link_libraries(spotify_source_test PRIVATE qiyaa_test_spotify_client)
target_compile_definitions(spotify_source_test PRIVATE QIYAA_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/data")
qiyaa_add_test(mp4_aac_test audio)
target_link_libraries(mp4_aac_test PRIVATE qiyaa_miniaudio)
target_compile_definitions(mp4_aac_test PRIVATE QIYAA_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/data")
qiyaa_add_test(ogg_vorbis_test audio)
target_link_libraries(ogg_vorbis_test PRIVATE qiyaa_miniaudio)
target_compile_definitions(ogg_vorbis_test PRIVATE QIYAA_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/data")
qiyaa_add_test(main_window_test audio core skins ui)
target_link_libraries(main_window_test PRIVATE qiyaa_test_core)
qiyaa_add_test(library_test audio core sources_yandex yandex)
target_link_libraries(library_test PRIVATE qiyaa_test_core qiyaa_test_yandex)
target_compile_definitions(library_test PRIVATE QIYAA_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/data")
qiyaa_add_test(track_navigator_test core)
qiyaa_add_test(queue_test core)
qiyaa_add_test(search_test core)
target_link_libraries(queue_test PRIVATE qiyaa_test_core)
qiyaa_add_test(lrclib_test core lrclib)
qiyaa_add_test(lyrics_test audio core)
target_link_libraries(lyrics_test PRIVATE qiyaa_test_core)
qiyaa_add_test(player_test audio core)
target_link_libraries(player_test PRIVATE qiyaa_test_core)
target_compile_definitions(player_test PRIVATE QIYAA_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/data")
qiyaa_add_test(sources_test audio core sources_yandex yandex)
target_link_libraries(sources_test PRIVATE qiyaa_test_yandex)
target_compile_definitions(sources_test PRIVATE QIYAA_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/data")
qiyaa_add_test(jam_mode_test audio core sources_yandex yandex)
target_link_libraries(jam_mode_test PRIVATE qiyaa_test_core)
qiyaa_add_test(failures_test audio core sources_yandex yandex)
target_compile_definitions(failures_test PRIVATE QIYAA_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/data")
qiyaa_add_test(dsp_test audio skins ui vis)
qiyaa_add_test(windows_test app core ui)
qiyaa_add_test(settings_test app)
qiyaa_add_test(account_test app)
qiyaa_add_test(spotify_account_test app)
target_link_libraries(spotify_account_test PRIVATE qiyaa_test_spotify)
qiyaa_add_test(screenshots_test audio core skins ui)
qiyaa_add_test(translations_test app ui)
target_compile_definitions(translations_test PRIVATE QIYAA_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
target_compile_definitions(screenshots_test PRIVATE QIYAA_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/data")
# A realistic 2560x1440 virtual screen (the offscreen default is 800x600).
# Not on Windows: Qt splits platform arguments on ':', which breaks "C:/...".
if(NOT WIN32)
    set_tests_properties(windows_test PROPERTIES ENVIRONMENT
        "QT_QPA_PLATFORM=offscreen:configfile=${CMAKE_CURRENT_SOURCE_DIR}/data/screen-2560x1440.json;QIYAA_AUDIO_BACKEND=null")
endif()

# The jam: only where it's built (Qt WebSockets). The client talks to a QWebSocketServer on localhost, and over
# TLS to a server that goes silent.
if(QIYAA_HAVE_JAM)
    add_library(qiyaa_test_jam STATIC
        support/jam_stub_server.cpp support/jam_stub_server.h
        support/silent_wss_server.cpp support/silent_wss_server.h)
    target_link_libraries(qiyaa_test_jam PUBLIC qiyaa_test_support qiyaa_jam)
    target_compile_definitions(qiyaa_test_jam PRIVATE QIYAA_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/data")
    qiyaa_target_defaults(qiyaa_test_jam)
    qiyaa_add_test(jam_test jam)
    target_link_libraries(jam_test PRIVATE qiyaa_test_jam)
    qiyaa_add_test(jam_host_test audio core jam sources_yandex yandex)
    target_link_libraries(jam_host_test PRIVATE qiyaa_test_core qiyaa_test_jam)
    target_link_libraries(windows_test PRIVATE qiyaa_test_jam qiyaa_test_spotify)
    qiyaa_add_test(jam_window_test app audio core jam skins ui yandex)
    target_link_libraries(jam_window_test PRIVATE qiyaa_test_jam)
    qiyaa_add_test(jam_bridge_test app audio core jam skins ui yandex)
    target_link_libraries(jam_bridge_test PRIVATE qiyaa_test_jam)
    target_compile_definitions(jam_window_test PRIVATE QIYAA_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/data")
    # Against a real jam server: QIYAA_JAM_TEST_SERVER (its PUBLIC_URL), or the test skips.
    qiyaa_add_test(jam_e2e_test app audio core jam ui yandex)
    target_link_libraries(jam_e2e_test PRIVATE qiyaa_test_core)
    target_compile_definitions(jam_e2e_test PRIVATE QIYAA_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/data")
endif()

# Telemetry: only where it's built (QIYAA_WITH_TELEMETRY). crash_probe is the child that crashes
# for the crash-report test.
if(QIYAA_HAVE_TELEMETRY)
    qt_add_executable(crash_probe crash_probe.cpp)
    target_link_libraries(crash_probe PRIVATE qiyaa_telemetry)
    qiyaa_target_defaults(crash_probe)
    qiyaa_add_test(telemetry_test app audio core skins telemetry ui yandex)
    target_compile_definitions(telemetry_test PRIVATE QIYAA_CRASH_PROBE="$<TARGET_FILE:crash_probe>")
    add_dependencies(telemetry_test crash_probe)
endif()

# MPRIS: only where it's built (Linux with Qt D-Bus; macOS Qt has D-Bus too,
# but no MPRIS). It needs a session bus, so CTest starts a private one;
# without dbus-run-session the test skips itself.
if(QIYAA_HAVE_MPRIS)
    qt_add_executable(mpris_test mpris_test.cpp)
    target_link_libraries(mpris_test PRIVATE qiyaa_core qiyaa_integrations qiyaa_sources_yandex Qt6::Test Qt6::DBus)
    qiyaa_target_defaults(mpris_test)
    find_program(DBUS_RUN_SESSION dbus-run-session)
    if(DBUS_RUN_SESSION)
        add_test(NAME mpris_test COMMAND ${DBUS_RUN_SESSION} -- $<TARGET_FILE:mpris_test>)
    else()
        add_test(NAME mpris_test COMMAND mpris_test)
    endif()
    set_tests_properties(mpris_test PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QIYAA_AUDIO_BACKEND=null")
endif()

# Milkdrop: rendering needs an OpenGL 3.3 context. The offscreen platform has
# none, so the rendering tests also run with Mesa's software OpenGL: on Linux
# (with Qt's xcb plugin and Xvfb) on a virtual X server, on Windows when
# QIYAA_TEST_MESA_DIR holds mesa-dist-win's opengl32.dll and libgallium_wgl.dll.
# Elsewhere they skip themselves.
set(QIYAA_TEST_MESA_DIR "" CACHE PATH "Windows: Mesa's opengl32.dll and libgallium_wgl.dll for milkdrop_gl_test")
if(QIYAA_HAVE_MILKDROP)
    qiyaa_add_test(milkdrop_test audio skins ui vis)
    set(milkdrop_gl_functions rendersWithProjectM blackPictureIsNoticed fullScreenTakesOverRenderingAndGivesItBack
        theViewFollowsTheFrameWhenTheSkinChanges)
    find_program(XVFB_RUN xvfb-run)
    if(XVFB_RUN AND TARGET Qt6::QXcbIntegrationPlugin)
        add_test(NAME milkdrop_gl_test COMMAND ${XVFB_RUN} -a -s "-screen 0 1280x1024x24 +extension GLX"
                 $<TARGET_FILE:milkdrop_test> ${milkdrop_gl_functions})
        # Fail instead of skipping: here OpenGL must work.
        set_tests_properties(milkdrop_gl_test PROPERTIES
            ENVIRONMENT "QT_QPA_PLATFORM=xcb;QIYAA_EXPECT_GL=1;LIBGL_ALWAYS_SOFTWARE=1;QIYAA_AUDIO_BACKEND=null")
    elseif(WIN32 AND QIYAA_TEST_MESA_DIR)
        # An opengl32.dll next to the executable comes before the system's.
        add_custom_command(TARGET milkdrop_test POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different ${QIYAA_TEST_MESA_DIR}/opengl32.dll
                    ${QIYAA_TEST_MESA_DIR}/libgallium_wgl.dll $<TARGET_FILE_DIR:milkdrop_test>)
        add_test(NAME milkdrop_gl_test COMMAND milkdrop_test ${milkdrop_gl_functions})
        set_tests_properties(milkdrop_gl_test PROPERTIES TIMEOUT 300
            ENVIRONMENT "QT_QPA_PLATFORM=windows;QIYAA_EXPECT_GL=1;GALLIUM_DRIVER=llvmpipe;QIYAA_AUDIO_BACKEND=null")
    endif()
endif()
