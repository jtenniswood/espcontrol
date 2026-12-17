#include "esphome/core/defines.h"

#ifdef USE_ESP_IDF
#include "sdkconfig.h"

#if defined(CONFIG_IDF_TARGET_ESP32P4) && defined(ESPCONTROL_P4_V3_CACHE_STARTUP_WORKAROUND)
#include "esp_idf_version.h"

#if ESP_IDF_VERSION == ESP_IDF_VERSION_VAL(6, 1, 1)
#include "hal/cache_ll.h"

// ESP-IDF #19369: P4 v3.x can stall the shared data cache while FreeRTOS
// creates its first task. Restore the L1 data-cache arbitration default
// before the scheduler starts. Keep the instruction and L2 caches as set
// by ESP-IDF.
__attribute__((constructor(101))) static void restore_p4_l1_data_cache_arbitration() {
  cache_ll_preload_set_strategy(1, CACHE_TYPE_DATA, CACHE_LL_ID_ALL, CACHE_LL_PRELOAD_UNTIL_FETCH_DONE);
}
#endif
#endif
#endif
