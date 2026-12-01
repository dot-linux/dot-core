project(dot-locales)
set(TARGET dot-locales)

set(SOURCES
    localesservice.cpp
    localesservice.h
    main.cpp
)

add_executable(${TARGET} ${SOURCES})
target_link_libraries(${TARGET}
    Dot::ToolkitBase
    dot-core-common
)

configure_file(org.dot.Locales.service.in org.dot.Locales.service @ONLY)
configure_file(dot-locales.service.in dot-locales.service @ONLY)

install(TARGETS ${TARGET} DESTINATION ${CMAKE_INSTALL_LIBEXECDIR})
install(FILES org.dot.Locales.conf DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/dbus-1/system.d)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/org.dot.Locales.service
        DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/dbus-1/system-services)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/dot-locales.service DESTINATION lib/systemd/system)
install(FILES org.dot.locales.policy DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/polkit-1/actions)
