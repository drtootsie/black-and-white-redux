cmake_minimum_required(VERSION 3.16)
project(black_and_white_redux VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(SDL2 REQUIRED)

set(SOURCES
    src/main.cpp
    src/world.cpp
    src/achievements.cpp
    src/xbox_cert.cpp
)

if(CMAKE_SYSTEM_NAME STREQUAL "WindowsStore")
    add_executable(black_and_white_redux WIN32 ${SOURCES})
    configure_file(
        ${CMAKE_CURRENT_SOURCE_DIR}/uwp/Package.appxmanifest
        ${CMAKE_CURRENT_BINARY_DIR}/Package.appxmanifest
        COPYONLY
    )
    file(COPY ${CMAKE_CURRENT_SOURCE_DIR}/uwp/Assets DESTINATION ${CMAKE_CURRENT_BINARY_DIR})
else()
    add_executable(black_and_white_redux ${SOURCES})
endif()

target_include_directories(black_and_white_redux PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${SDL2_INCLUDE_DIRS}
)

if(TARGET SDL2::SDL2)
    target_link_libraries(black_and_white_redux PRIVATE
        $<TARGET_NAME_IF_EXISTS:SDL2::SDL2main>
        SDL2::SDL2
    )
else()
    target_link_libraries(black_and_white_redux PRIVATE ${SDL2_LIBRARIES})
endif()

if(MSVC)
    target_compile_options(black_and_white_redux PRIVATE /W4)
else()
    target_compile_options(black_and_white_redux PRIVATE -Wall -Wextra -Wpedantic)
endif()

if(NOT CMAKE_SYSTEM_NAME STREQUAL "WindowsStore")
    include(CTest)
    if(BUILD_TESTING)
        add_executable(test_god_hand
            tests/test_god_hand.cpp
        )
        target_include_directories(test_god_hand PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
        if(MSVC)
            target_compile_options(test_god_hand PRIVATE /W4)
        else()
            target_compile_options(test_god_hand PRIVATE -Wall -Wextra -Wpedantic)
        endif()
        add_test(NAME god_hand_tests COMMAND test_god_hand)

        add_executable(test_world
            tests/test_world.cpp
            src/world.cpp
        )
        target_include_directories(test_world PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
        if(MSVC)
            target_compile_options(test_world PRIVATE /W4)
        else()
            target_compile_options(test_world PRIVATE -Wall -Wextra -Wpedantic)
        endif()
        add_test(NAME world_tests COMMAND test_world)

        add_executable(test_creature
            tests/test_creature.cpp
        )
        target_include_directories(test_creature PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
        if(MSVC)
            target_compile_options(test_creature PRIVATE /W4)
        else()
            target_compile_options(test_creature PRIVATE -Wall -Wextra -Wpedantic)
        endif()
        add_test(NAME creature_tests COMMAND test_creature)

        add_executable(test_xbox_cert
            tests/test_xbox_cert.cpp
            src/world.cpp
            src/xbox_cert.cpp
        )
        target_include_directories(test_xbox_cert PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
        if(MSVC)
            target_compile_options(test_xbox_cert PRIVATE /W4)
        else()
            target_compile_options(test_xbox_cert PRIVATE -Wall -Wextra -Wpedantic)
        endif()
        add_test(NAME xbox_cert_tests COMMAND test_xbox_cert)

        add_executable(test_game_feel
            tests/test_game_feel.cpp
        )
        target_include_directories(test_game_feel PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
        if(MSVC)
            target_compile_options(test_game_feel PRIVATE /W4)
        else()
            target_compile_options(test_game_feel PRIVATE -Wall -Wextra -Wpedantic)
        endif()
        add_test(NAME game_feel_tests COMMAND test_game_feel)

        add_executable(test_achievements
            tests/test_achievements.cpp
            src/achievements.cpp
            src/world.cpp
        )
        target_include_directories(test_achievements PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
        if(MSVC)
            target_compile_options(test_achievements PRIVATE /W4)
        else()
            target_compile_options(test_achievements PRIVATE -Wall -Wextra -Wpedantic)
        endif()
        add_test(NAME achievement_tests COMMAND test_achievements)
    endif()
endif()
