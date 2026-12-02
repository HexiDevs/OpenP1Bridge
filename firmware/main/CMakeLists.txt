idf_component_register(
    SRCS "main.c"
    INCLUDE_DIRS "."
    REQUIRES esp_wifi esp_http_server esp_netif nvs_flash esp_event
)

littlefs_create_partition_image(storage ../www FLASH_IN_PROJECT)
