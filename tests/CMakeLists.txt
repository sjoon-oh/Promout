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

add_executable(test_promptgraphmodel
    test_promptgraphmodel.cpp
)

target_link_libraries(test_promptgraphmodel
    PRIVATE
        Promout_core
        Qt6::Test
)

add_test(NAME promptgraphmodel COMMAND test_promptgraphmodel)


add_executable(test_promptcommandregistry
    test_promptcommandregistry.cpp
)

target_link_libraries(test_promptcommandregistry
    PRIVATE
        Promout_core
        Qt6::Test
)

add_test(NAME promptcommandregistry COMMAND test_promptcommandregistry)
