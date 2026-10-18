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
