project(dot-applications-folder)
set(TARGET dot-applications-folder)

set(SOURCES
    applicationsfolderservice.cpp
    applicationsfolderservice.h
    main.cpp
)

add_executable(${TARGET} ${SOURCES})
target_link_libraries(${TARGET}
    Dot::ToolkitBase
    dot-core-common
)

configure_file(org.dot.ApplicationsFolder.service.in org.dot.ApplicationsFolder.service @ONLY)
configure_file(dot-applications-folder.service.in dot-applications-folder.service @ONLY)

install(TARGETS ${TARGET} DESTINATION ${CMAKE_INSTALL_LIBEXECDIR})
install(FILES org.dot.ApplicationsFolder.conf DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/dbus-1/system.d)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/org.dot.ApplicationsFolder.service
        DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/dbus-1/system-services)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/dot-applications-folder.service DESTINATION lib/systemd/system)
install(FILES org.dot.applications-folder.policy DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/polkit-1/actions)
