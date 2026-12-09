idf_component_register(
    SRCS
        "main.c"
        "app_mode.c"
        "boot_button.c"
        "wifi.c"
        "captive_portal.c"
        "mdns_service.c"
        "storage.c"
        "led.c"
        "led_status.c"
        "espnow_packet.c"
        "espnow_link.c"
        "espnow_forward.c"
        "power_input.c"
        "rs485.c"
        "settings.c"
        "text_util.c"
        "pin_lock.c"
        "status.c"
        "hardware.c"
        "log_buffer.c"
        "p1/p1.c"
        "p1/p1_http.c"
        "p1/p1_dsmr.c"
        "p1/p1_source_local.c"
        "p1/p1_source_esphome.c"
        "p1/p1_source_homewizard.c"
        "p1/p1_source_homeassistant.c"
        "p1/p1_source_espnow.c"
        "p1/p1_source_auto.c"
        "sunspec/sunspec.c"
        "sunspec/modbus_slave.c"
        "sunspec/modbus_crc.c"
        "sunspec/sunspec_model.c"
        "sunspec/profile_solaredge.c"
        "sunspec/profile_generic.c"
        "sunspec/profile_growatt.c"
        "mqtt/mqtt.c"
        "mqtt/mqtt_setters.c"
        "mqtt/mqtt_handlers.c"
        "mqtt/mqtt_discovery.c"
        "mqtt/handlers/handler_activated.c"
        "mqtt/setters/setter_status.c"
        "mqtt/setters/setter_power.c"
        "mqtt/setters/setter_energy_import.c"
        "mqtt/setters/setter_energy_export.c"
        "mqtt/setters/setter_gas.c"
        "mqtt/setters/setter_activated.c"
        "http_server.c"
        "ota.c"
        "websocket.c"
        "jsonrpc.c"
        "commands/commands.c"
        "commands/cmd_status.c"
        "commands/cmd_hardware.c"
        "commands/cmd_settings.c"
        "commands/cmd_wifi_scan.c"
        "commands/cmd_p1_sources.c"
        "commands/cmd_sunspec_types.c"
        "commands/cmd_logs.c"
        "commands/cmd_discover_p1.c"
        "commands/cmd_list_ha_entities.c"
        "commands/cmd_espnow.c"
        "commands/cmd_restart.c"
        "commands/cmd_activated.c"
        "commands/cmd_unlock.c"
        "commands/cmd_locked.c"
        "commands/cmd_ping.c"
        "commands/cmd_factory_reset.c"
    INCLUDE_DIRS "." "commands" "p1" "mqtt" "sunspec"
    REQUIRES esp_wifi esp_http_server esp_http_client esp_netif nvs_flash esp_event esp_timer lwip esp_driver_gpio esp_driver_uart esp_adc app_update spi_flash mdns
)

# Release builds pass the GitHub tag in as APP_VERSION_STRING (without the
# leading "v"), so the app reports the same version as the released assets.
if(DEFINED APP_VERSION_STRING AND NOT "${APP_VERSION_STRING}" STREQUAL "")
    target_compile_definitions(${COMPONENT_LIB} PRIVATE
        APP_VERSION="${APP_VERSION_STRING}")
endif()

# Build the SvelteKit webapp and stage it into ../www before the LittleFS image
# is generated, so `idf.py build` produces a complete, up-to-date image.
add_custom_target(webapp ALL
    COMMAND bash "${CMAKE_CURRENT_LIST_DIR}/../scripts/build_webapp.sh"
    WORKING_DIRECTORY "${CMAKE_CURRENT_LIST_DIR}/.."
    COMMENT "Building webapp"
    USES_TERMINAL
)

littlefs_create_partition_image(storage ../www FLASH_IN_PROJECT DEPENDS webapp)
