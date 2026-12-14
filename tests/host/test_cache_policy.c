/* Host test for kk_cache_policy.h (pure helpers extracted from kk_content.c).
 * Compiled outside the project test CMakeLists (owned by another task). */
#include <assert.h>
#include <inttypes.h>
#include <stdio.h>
#include <string.h>

#include "kk_cache_policy.h"

#define RESERVE 64u /* KK_SETTINGS_NVS_RESERVE_ENTRIES */

static int checks;
#define CHECK(cond) do { \
    checks++; \
    if (!(cond)) { printf("FAIL line %d: %s\n", __LINE__, #cond); return 1; } \
} while (0)

int main(void)
{
    /* --- hash identity / sensitivity ------------------------------------ */
    const char *a = "Kukushka headline A";
    const char *b = "Kukushka headline B";
    uint32_t ha1 = kk_cache_hash(KK_CACHE_FNV_SEED, a, strlen(a));
    uint32_t ha2 = kk_cache_hash(KK_CACHE_FNV_SEED, a, strlen(a));
    uint32_t hb = kk_cache_hash(KK_CACHE_FNV_SEED, b, strlen(b));
    CHECK(ha1 == ha2);
    CHECK(ha1 != hb);
    CHECK(kk_cache_hash(KK_CACHE_FNV_SEED, "", 0) == KK_CACHE_FNV_SEED);
    /* continuation differs from a fresh seed (prefix ordering matters) */
    uint32_t cont = kk_cache_hash(ha1, b, strlen(b));
    uint32_t fresh = kk_cache_hash(KK_CACHE_FNV_SEED, b, strlen(b));
    CHECK(cont != fresh);
    printf("hash: ident=0x%08" PRIx32 " changed=0x%08" PRIx32 "\n", ha1, hb);

    /* --- NVS blob entry estimates (sizes measured from the real structs) - */
    CHECK(kk_cache_blob_entries(0) == 2);      /* index + 1 chunk header */
    CHECK(kk_cache_blob_entries(32) == 3);
    CHECK(kk_cache_blob_entries(33) == 4);
    CHECK(kk_cache_blob_entries(2512) == 81);  /* news_cache_t  = 6 items */
    CHECK(kk_cache_blob_entries(168) == 8);    /* wx_cache_t */
    CHECK(kk_cache_blob_entries(224) == 9);    /* fx_cache_t */
    CHECK(kk_cache_blob_entries(1116) == 37);  /* settings content blob */
    printf("entries: news=%zu wx=%zu fx=%zu content=%zu\n",
           kk_cache_blob_entries(2512), kk_cache_blob_entries(168),
           kk_cache_blob_entries(224), kk_cache_blob_entries(1116));

    /* --- settings reserve preflight ------------------------------------- */
    size_t news_need = kk_cache_blob_entries(2512); /* 81 */
    CHECK(kk_cache_has_room(185, news_need, RESERVE));  /* estimated 16 KB steady state */
    CHECK(kk_cache_has_room(563, news_need, RESERVE));  /* 28 KB partition */
    CHECK(kk_cache_has_room(RESERVE + news_need, news_need, RESERVE)); /* exact boundary */
    CHECK(!kk_cache_has_room(RESERVE + news_need - 1, news_need, RESERVE));
    CHECK(!kk_cache_has_room(100, news_need, RESERVE)); /* low partition: skip */
    printf("room: 16KB(185)=%d 28KB(563)=%d boundary=%d low(100)=%d\n",
           kk_cache_has_room(185, news_need, RESERVE),
           kk_cache_has_room(563, news_need, RESERVE),
           kk_cache_has_room(RESERVE + news_need, news_need, RESERVE),
           kk_cache_has_room(100, news_need, RESERVE));

    /* --- write-due decision --------------------------------------------- */
    time_t t = 1700000000;
    uint32_t fp = 0xAABBCCDDu;
    CHECK(!kk_cache_write_due(true, fp, fp, t, t));            /* unchanged */
    CHECK(!kk_cache_write_due(true, fp, fp, 0, t));            /* unchanged after boot */
    CHECK(kk_cache_write_due(false, 0, fp, 0, t));             /* first write after boot */
    CHECK(kk_cache_write_due(true, fp - 1, fp, 0, t));         /* changed, unknown saved_at */
    CHECK(!kk_cache_write_due(true, fp - 1, fp, t - 1800, t)); /* changed, 30 min: capped */
    CHECK(!kk_cache_write_due(true, fp - 1, fp, t - 3599, t));
    CHECK(kk_cache_write_due(true, fp - 1, fp, t - 3600, t));  /* 1 h reached: allowed */
    CHECK(kk_cache_write_due(true, fp - 1, fp, t + 60, t));    /* clock went back: not blocked */
    printf("write_due: unchanged=%d changed_first=%d changed_30min=%d changed_60min=%d\n",
           kk_cache_write_due(true, fp, fp, 0, t),
           kk_cache_write_due(false, 0, fp, 0, t),
           kk_cache_write_due(true, fp - 1, fp, t - 1800, t),
           kk_cache_write_due(true, fp - 1, fp, t - 3600, t));

    /* --- steady-state news simulation -----------------------------------
     * 15-minute refresh, content changes on every refresh (worst case).
     * Old firmware: 5 writes in 70 min. New policy: 2 writes. */
    {
        int writes = 0;
        bool valid = true;           /* cache loaded from NVS after boot */
        uint32_t saved_fp = 0x1111u;
        time_t saved_at = 0;         /* unknown after boot */
        uint32_t content_fp = saved_fp;
        for (int i = 0; i < 6; i++) {
            time_t now = t + (time_t)i * 15 * 60;
            content_fp = 0x1000u + (uint32_t)i; /* every refresh changes */
            if (kk_cache_write_due(valid, saved_fp, content_fp, saved_at, now)) {
                writes++;
                saved_fp = content_fp;
                saved_at = now;
                valid = true;
            }
        }
        CHECK(writes == 2); /* t+0 (first change) and t+60min */
        printf("sim changed-every-15min: 6 refreshes -> %d writes (old policy: 6)\n", writes);
    }
    /* identical content every 15 min: zero writes, including across reboot */
    {
        int writes = 0;
        bool valid = true;
        uint32_t fp_const = 0x2222u;
        uint32_t saved_fp = fp_const;
        time_t saved_at = 0;
        for (int i = 0; i < 8; i++) {
            time_t now = t + (time_t)i * 15 * 60;
            if (kk_cache_write_due(valid, saved_fp, fp_const, saved_at, now)) {
                writes++;
            }
        }
        CHECK(writes == 0);
        printf("sim steady feed: 8 identical refreshes -> %d writes\n", writes);
    }

    printf("%d checks, 0 failures\n", checks);
    return 0;
}
