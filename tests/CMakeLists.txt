include(GoogleTest)

add_executable(computer-center-tests
	test_alarm.cpp
	test_app.cpp
	test_collectors.cpp
	test_history.cpp
	test_journal.cpp
	test_links.cpp
	test_recording.cpp
	test_sensor.cpp
	test_storage.cpp
	test_ui.cpp)
target_link_libraries(computer-center-tests PRIVATE cc_ui cc_core cc_warnings GTest::gtest_main)
target_compile_definitions(computer-center-tests PRIVATE
	TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data"
	HELPER_PATH="$<TARGET_FILE:computer-center-helper>")
add_dependencies(computer-center-tests computer-center-helper)
gtest_discover_tests(computer-center-tests DISCOVERY_TIMEOUT 30)
