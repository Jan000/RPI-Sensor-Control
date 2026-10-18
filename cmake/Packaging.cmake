# Installation und Debian-Paket (CPack).

set(DESTILLATOR_WEB_DIST "${PROJECT_SOURCE_DIR}/web/dist" CACHE PATH "Gebaute Web-UI")

install(FILES config/destillator.toml DESTINATION ${CMAKE_INSTALL_DATADIR}/destillator)
install(FILES packaging/systemd/destillator.service DESTINATION lib/systemd/system)
install(FILES packaging/networkmanager/destillator-captive.conf
  DESTINATION /etc/NetworkManager/dnsmasq-shared.d)
install(FILES packaging/polkit/50-destillator.rules DESTINATION ${CMAKE_INSTALL_DATADIR}/polkit-1/rules.d)
install(PROGRAMS packaging/kiosk/destillator-kiosk.sh DESTINATION lib/destillator)
install(FILES packaging/kiosk/destillator-kiosk.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/destillator)
install(FILES README.md DESTINATION ${CMAKE_INSTALL_DOCDIR})
if(EXISTS "${DESTILLATOR_WEB_DIST}/index.html")
  install(DIRECTORY "${DESTILLATOR_WEB_DIST}/" DESTINATION ${CMAKE_INSTALL_DATADIR}/destillator/web)
else()
  message(WARNING "Web-UI nicht gebaut (${DESTILLATOR_WEB_DIST}) – Paket enthält keine Oberfläche")
endif()

set(CPACK_GENERATOR "DEB")
set(CPACK_PACKAGE_NAME "destillator")
set(CPACK_PACKAGE_VENDOR "Jan Kiefer")
set(CPACK_PACKAGE_CONTACT "Jan Kiefer")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "${PROJECT_DESCRIPTION}")
set(CPACK_DEBIAN_FILE_NAME DEB-DEFAULT)
set(CPACK_DEBIAN_PACKAGE_SECTION "misc")
set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)
set(CPACK_DEBIAN_PACKAGE_DEPENDS "adduser, curl")
set(CPACK_DEBIAN_PACKAGE_RECOMMENDS "chromium, network-manager, polkitd")
set(CPACK_DEBIAN_PACKAGE_CONTROL_EXTRA
  "${PROJECT_SOURCE_DIR}/packaging/debian/postinst;${PROJECT_SOURCE_DIR}/packaging/debian/prerm;${PROJECT_SOURCE_DIR}/packaging/debian/postrm")
set(CPACK_DEBIAN_PACKAGE_CONTROL_STRICT_PERMISSION ON)
include(CPack)
