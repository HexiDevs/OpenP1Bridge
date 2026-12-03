idf_component_register(
    SRCS
        "main.c"
        "wifi.c"
        "captive_portal.c"
        "mdns_service.c"
        "storage.c"
        "led.c"
        "settings.c"
        "http_server.c"
        "websocket.c"
        "jsonrpc.c"
        "commands/commands.c"
        "commands/cmd_ping.c"
        "commands/cmd_status.c"
        "commands/cmd_settings.c"
        "commands/cmd_wifi_scan.c"
        "commands/cmd_restart.c"
    INCLUDE_DIRS "." "commands"
    REQUIRES esp_wifi esp_http_server esp_netif nvs_flash esp_event esp_timer lwip
)

littlefs_create_partition_image(storage ../www FLASH_IN_PROJECT)
