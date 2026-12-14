/* Kukushka 2.0 - NVS cache write policy (pure helpers, no ESP-IDF deps).
 *
 * The content cache is best-effort data sharing a small NVS partition with
 * settings. These helpers decide whether a persisted cache write is allowed:
 * unchanged data and writes inside the rate-limit window are skipped, and a
 * write must never consume the NVS entries reserved for settings.
 *
 * Header-only and host-testable on purpose: the firmware build compiles it as
 * part of kk_content.c, and a plain host test can include it directly.
 */
#ifndef KK_CACHE_POLICY_H
#define KK_CACHE_POLICY_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <time.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Flash-wear cap: at most one persisted write per blob per hour. */
#define KK_CACHE_MIN_WRITE_INTERVAL_S (60 * 60)
/* NVS entry size in bytes (see nvs_constants.h in nvs_flash). */
#define KK_CACHE_ENTRY_SIZE 32u
#define KK_CACHE_FNV_SEED 2166136261u

/* FNV-1a over a byte range; only "did this value change" matters, not the hash
 * strength. Feed the previous value to continue a hash, or KK_CACHE_FNV_SEED to
 * start a new one. */
static inline uint32_t kk_cache_hash(uint32_t hash, const void *data, size_t len)
{
    const uint8_t *p = (const uint8_t *)data;
    for (size_t i = 0; i < len; i++) {
        hash ^= p[i];
        hash *= 16777619u;
    }
    return hash;
}

/* Estimate of the NVS entries one blob occupies: a blob-index entry, one chunk
 * metadata entry and 32-byte data entries. A chunk split can add one metadata
 * entry per page touched; that rare case is caught by the reactive recovery in
 * kk_settings instead. */
static inline size_t kk_cache_blob_entries(size_t blob_size)
{
    return 2u + (blob_size + KK_CACHE_ENTRY_SIZE - 1) / KK_CACHE_ENTRY_SIZE;
}

/* Preflight result: room for the blob without eating the settings reserve.
 * available_entries comes from nvs_get_stats(); the reserve is
 * KK_SETTINGS_NVS_RESERVE_ENTRIES from kk_settings.h. */
static inline bool kk_cache_has_room(size_t available_entries, size_t needed_entries,
                                     size_t reserve_entries)
{
    return available_entries >= reserve_entries + needed_entries;
}

/* True when changed data may be persisted now. saved_at == 0 means the last
 * persisted time is unknown (just after boot), so the first change is written
 * immediately; after that writes are capped at one per hour. */
static inline bool kk_cache_write_due(bool state_valid, uint32_t state_fingerprint,
                                      uint32_t fingerprint, time_t saved_at, time_t now)
{
    if (state_valid && state_fingerprint == fingerprint) {
        return false;
    }
    if (saved_at != 0 && now >= saved_at && now - saved_at < KK_CACHE_MIN_WRITE_INTERVAL_S) {
        return false;
    }
    return true;
}

#ifdef __cplusplus
}
#endif

#endif /* KK_CACHE_POLICY_H */
