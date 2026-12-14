/* Minimal RSS 2.0 / Atom title extractor.
 *
 * Deliberately dependency-free and host-testable: the firmware needs only the
 * title, link, source and a stable hash for deduplication, not a full XML
 * DOM. HTML in titles is stripped and entities decoded.
 */
#ifndef KK_RSS_H
#define KK_RSS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define KK_RSS_TITLE_MAX 160
#define KK_RSS_LINK_MAX 200
#define KK_RSS_SOURCE_MAX 48

typedef struct {
    char title[KK_RSS_TITLE_MAX + 1];
    char link[KK_RSS_LINK_MAX + 1];
    char source[KK_RSS_SOURCE_MAX + 1];
    uint32_t hash;
    int64_t published; /* 0 when the feed does not provide a usable date */
} kk_rss_item_t;

/* Parses up to max items. Returns the count, 0 for an empty/invalid document. */
/* Case-insensitive search in UTF-8 feed titles. */
bool kk_rss_contains_casefold(const char *text, const char *needle, size_t needle_len);

/* Returns the item count or -1 if the body is not a recognized feed document. */
int kk_rss_parse(const char *xml, size_t len, kk_rss_item_t *out, int max, const char *source);

/* FNV-1a, stable across reboots; used to deduplicate items. */
uint32_t kk_rss_hash(const char *text);

#ifdef __cplusplus
}
#endif

#endif /* KK_RSS_H */
