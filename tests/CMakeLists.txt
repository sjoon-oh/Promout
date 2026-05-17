add_executable(test_appcore
    test_appcore.cpp
)

target_link_libraries(test_appcore
    PRIVATE
        Promout_core
        Qt6::Test
)

add_test(NAME appcore COMMAND test_appcore)

add_executable(test_promptrepository
    test_promptrepository.cpp
)

target_link_libraries(test_promptrepository
    PRIVATE
        Promout_core
        Qt6::Test
)

add_test(NAME promptrepository COMMAND test_promptrepository)
