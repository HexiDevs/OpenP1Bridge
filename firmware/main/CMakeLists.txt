idf_component_register(
    SRCS
        "main.c"
        "wifi.c"
        "captive_portal.c"
        "mdns_service.c"
        "storage.c"
        "led.c"
        "settings.c"
        "status.c"
        "p1.c"
        "p1_http.c"
        "p1_dsmr.c"
        "p1_source_local.c"
        "p1_source_esphome.c"
        "p1_source_homewizard.c"
        "p1_source_homeassistant.c"
        "http_server.c"
        "websocket.c"
        "jsonrpc.c"
        "commands/commands.c"
        "commands/cmd_status.c"
        "commands/cmd_settings.c"
        "commands/cmd_wifi_scan.c"
        "commands/cmd_p1_sources.c"
        "commands/cmd_restart.c"
    INCLUDE_DIRS "." "commands"
    REQUIRES esp_wifi esp_http_server esp_http_client esp_netif nvs_flash esp_event esp_timer lwip esp_driver_gpio esp_driver_uart
)

# Build the SvelteKit webapp and stage it into ../www before the LittleFS image
# is generated, so `idf.py build` produces a complete, up-to-date image.
add_custom_target(webapp ALL
    COMMAND bash "${CMAKE_CURRENT_LIST_DIR}/../scripts/build_webapp.sh"
    WORKING_DIRECTORY "${CMAKE_CURRENT_LIST_DIR}/.."
    COMMENT "Building webapp"
    USES_TERMINAL
)

littlefs_create_partition_image(storage ../www FLASH_IN_PROJECT DEPENDS webapp)
