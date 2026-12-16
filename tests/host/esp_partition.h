#pragma once
struct esp_partition_t { size_t size; };
using esp_partition_mmap_handle_t=int;
enum {ESP_OK=0,ESP_PARTITION_TYPE_DATA,ESP_PARTITION_SUBTYPE_DATA_FAT,ESP_PARTITION_MMAP_DATA};
inline esp_partition_t *esp_partition_find_first(...) { return nullptr; }
inline int esp_partition_read(...) { return 1; }
inline int esp_partition_mmap(...) { return 1; }
inline void esp_partition_munmap(int) {}
