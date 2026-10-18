# --- core: Domänenlogik ohne Hardware- und Netzwerkabhängigkeiten -----------------
add_library(destillator_core STATIC
  core/types.cpp
  core/config.cpp
  core/executor.cpp
  core/rule.cpp
  core/sensor_service.cpp
  core/relay_service.cpp
  core/alarm_manager.cpp
  core/rule_engine.cpp
)
target_include_directories(destillator_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(destillator_core PUBLIC
  tomlplusplus::tomlplusplus nlohmann_json::nlohmann_json spdlog::spdlog Threads::Threads)
destillator_set_warnings(destillator_core)
if(NOT DESTILLATOR_ATOMIC64_WITHOUT_LIB)
  target_link_libraries(destillator_core PUBLIC atomic)
endif()

# --- hal: Treiber (MAX31865, BMP280, GPIO) und Mock-Geräte ------------------------
add_library(destillator_hal STATIC
  hal/max31865.cpp
  hal/bmp280.cpp
  hal/mock.cpp
  hal/hardware.cpp
  hal/linux/buses.cpp
  hal/linux/gpio.cpp
)
target_link_libraries(destillator_hal PUBLIC destillator_core PRIVATE PkgConfig::GPIOD)
destillator_set_warnings(destillator_hal)

# --- storage: SQLite-Persistenz und Messwert-Historie -----------------------------
add_library(destillator_storage STATIC
  storage/database.cpp
  storage/sqlite_store.cpp
  storage/history_store.cpp
)
target_link_libraries(destillator_storage PUBLIC destillator_core SQLiteCpp PRIVATE OpenSSL::Crypto)
destillator_set_warnings(destillator_storage)

# --- notify: Push-Benachrichtigungen (ntfy) ---------------------------------------
add_library(destillator_notify STATIC notify/ntfy_notifier.cpp)
target_link_libraries(destillator_notify PUBLIC destillator_core PRIVATE CURL::libcurl)
destillator_set_warnings(destillator_notify)

# --- system: Betriebssystem-Anbindung (NetworkManager per D-Bus, Zeitstatus) ------
add_library(destillator_system STATIC
  system/network_manager.cpp
  system/mock_network.cpp
  system/time_status.cpp
  system/wifi_supervisor.cpp
)
target_include_directories(destillator_system PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(destillator_system PUBLIC destillator_core PRIVATE PkgConfig::SYSTEMD)
destillator_set_warnings(destillator_system)

# --- api: HTTP/WebSocket-Server (Drogon) ------------------------------------------
add_library(destillator_api STATIC api/json.cpp api/server.cpp app/runtime.cpp app/sensor_poller.cpp)
target_link_libraries(destillator_api PUBLIC
  destillator_hal destillator_storage destillator_notify destillator_system Drogon::Drogon)
target_compile_definitions(destillator_api PRIVATE DESTILLATOR_VERSION="${PROJECT_VERSION}")
destillator_set_warnings(destillator_api)

# --- Programm --------------------------------------------------------------------
add_executable(destillator app/main.cpp)
target_link_libraries(destillator PRIVATE destillator_api CLI11::CLI11 PkgConfig::SYSTEMD)
target_compile_definitions(destillator PRIVATE DESTILLATOR_VERSION="${PROJECT_VERSION}")
destillator_set_warnings(destillator)
install(TARGETS destillator RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
