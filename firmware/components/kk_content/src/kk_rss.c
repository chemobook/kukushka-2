#include "kk_rss.h"

#include <ctype.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

/* --- small helpers ------------------------------------------------------- */

static const char *find_ci(const char *hay, size_t hay_len, const char *needle)
{
    size_t n = strlen(needle);
    if (n == 0 || hay_len < n) {
        return NULL;
    }
    for (size_t i = 0; i + n <= hay_len; i++) {
        size_t j = 0;
        while (j < n && tolower((unsigned char)hay[i + j]) == tolower((unsigned char)needle[j])) {
            j++;
        }
        if (j == n) {
            return hay + i;
        }
    }
    return NULL;
}

static void copy_cstr(char *dst, size_t dst_size, const char *src)
{
    size_t len = strlen(src);
    if (len >= dst_size) {
        len = dst_size - 1;
    }
    memcpy(dst, src, len);
    dst[len] = '\0';
}

static bool xml_space(unsigned char ch)
{
    return ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n';
}

static void copy_trimmed(char *dst, size_t dst_size, const char *src, size_t src_len)
{
    if (!dst || dst_size == 0) {
        return;
    }
    size_t start = 0;
    while (start < src_len && xml_space((unsigned char)src[start])) {
        start++;
    }
    size_t end = src_len;
    while (end > start && xml_space((unsigned char)src[end - 1])) {
        end--;
    }
    size_t len = end - start;
    if (len >= dst_size) {
        len = dst_size - 1;
        /* do not split a UTF-8 sequence */
        while (len > 0 && ((unsigned char)src[start + len] & 0xC0) == 0x80) {
            len--;
        }
    }
    memcpy(dst, src + start, len);
    dst[len] = '\0';
}

static size_t utf8_encode(uint32_t value, char encoded[4])
{
    if (value <= 0x7f) {
        encoded[0] = (char)value;
        return 1;
    }
    if (value <= 0x7ff) {
        encoded[0] = (char)(0xc0 | (value >> 6));
        encoded[1] = (char)(0x80 | (value & 0x3f));
        return 2;
    }
    if (value <= 0xffff) {
        encoded[0] = (char)(0xe0 | (value >> 12));
        encoded[1] = (char)(0x80 | ((value >> 6) & 0x3f));
        encoded[2] = (char)(0x80 | (value & 0x3f));
        return 3;
    }
    encoded[0] = (char)(0xf0 | (value >> 18));
    encoded[1] = (char)(0x80 | ((value >> 12) & 0x3f));
    encoded[2] = (char)(0x80 | ((value >> 6) & 0x3f));
    encoded[3] = (char)(0x80 | (value & 0x3f));
    return 4;
}

static size_t utf8_char_size(const char *text, size_t len)
{
    unsigned char lead = (unsigned char)text[0];
    if (lead < 0x80) {
        return 1;
    }
    size_t expected = lead >= 0xc2 && lead <= 0xdf ? 2 :
                      lead >= 0xe0 && lead <= 0xef ? 3 :
                      lead >= 0xf0 && lead <= 0xf4 ? 4 : 0;
    if (expected > len) {
        return 0;
    }
    for (size_t i = 1; i < expected; i++) {
        if (((unsigned char)text[i] & 0xc0) != 0x80) {
            return 0;
        }
    }
    return expected;
}

static uint32_t next_folded(const char **cursor, const char *end)
{
    const char *p = *cursor;
    unsigned char lead = (unsigned char)*p;
    size_t bytes = utf8_char_size(p, (size_t)(end - p));
    if (bytes < 2) {
        *cursor = p + 1;
        return lead >= 'A' && lead <= 'Z' ? lead + ('a' - 'A') : lead;
    }
    uint32_t code = lead & (0x7fu >> bytes);
    for (size_t i = 1; i < bytes; i++) {
        code = (code << 6) | ((unsigned char)p[i] & 0x3f);
    }
    *cursor = p + bytes;
    if ((code >= 0xc0 && code <= 0xde && code != 0xd7) ||
        (code >= 0x410 && code <= 0x42f)) {
        return code + 0x20;
    }
    if (code >= 0x400 && code <= 0x40f) {
        return code + 0x50;
    }
    if (code == 0x1e9e) {
        return 0xdf;
    }
    return code;
}

bool kk_rss_contains_casefold(const char *text, const char *needle, size_t needle_len)
{
    const char *text_end = text + strlen(text);
    const char *needle_end = needle + needle_len;
    for (const char *start = text; start < text_end;) {
        const char *a = start;
        const char *b = needle;
        next_folded(&start, text_end);
        while (a < text_end && b < needle_end) {
            if (next_folded(&a, text_end) != next_folded(&b, needle_end)) {
                break;
            }
            if (b == needle_end) {
                return true;
            }
        }
    }
    return false;
}

static void decode_entities(char *dst, size_t dst_size, const char *src)
{
    size_t out = 0;
    size_t len = strlen(src);
    for (size_t i = 0; src[i] && out + 1 < dst_size;) {
        if (src[i] != '&') {
            size_t bytes = utf8_char_size(src + i, len - i);
            if (!bytes) {
                i++;
                continue;
            }
            if (out + bytes >= dst_size) {
                break;
            }
            memcpy(dst + out, src + i, bytes);
            out += bytes;
            i += bytes;
            continue;
        }
        struct {
            const char *ent;
            char ch;
        } static const map[] = {
            {"&amp;", '&'}, {"&lt;", '<'}, {"&gt;", '>'}, {"&quot;", '"'},
            {"&apos;", '\''}, {"&#39;", '\''}, {"&#x27;", '\''}, {"&nbsp;", ' '},
        };
        int matched = 0;
        for (size_t m = 0; m < sizeof(map) / sizeof(map[0]); m++) {
            size_t el = strlen(map[m].ent);
            if (strncmp(src + i, map[m].ent, el) == 0) {
                dst[out++] = map[m].ch;
                i += el;
                matched = 1;
                break;
            }
        }
        if (matched) {
            continue;
        }
        if (src[i + 1] == '#') {
            int base = 10;
            size_t j = i + 2;
            if (src[j] == 'x' || src[j] == 'X') {
                base = 16;
                j++;
            }
            long value = 0;
            size_t digits = 0;
            while (src[j] && digits < 7) {
                int c = (unsigned char)src[j];
                int d = -1;
                if (c >= '0' && c <= '9') {
                    d = c - '0';
                } else if (base == 16 && c >= 'a' && c <= 'f') {
                    d = c - 'a' + 10;
                } else if (base == 16 && c >= 'A' && c <= 'F') {
                    d = c - 'A' + 10;
                }
                if (d < 0) {
                    break;
                }
                value = value * base + d;
                digits++;
                j++;
            }
            if (digits > 0 && src[j] == ';' && value <= 0x10ffff &&
                (value >= 0x20 || xml_space((unsigned char)value)) &&
                (value < 0xd800 || value > 0xdfff)) {
                char encoded[4];
                size_t bytes = utf8_encode((uint32_t)value, encoded);
                if (out + bytes >= dst_size) {
                    break;
                }
                memcpy(dst + out, encoded, bytes);
                out += bytes;
                i = j + 1;
                continue;
            }
        }
        dst[out++] = src[i++];
    }
    dst[out] = '\0';
}

/* Removes CDATA wrappers, HTML tags and decodes entities. */
static void clean_text(char *dst, size_t dst_size, const char *src, size_t src_len)
{
    const char *s = src;
    size_t len = src_len;
    while (len > 0 && xml_space((unsigned char)s[0])) {
        s++;
        len--;
    }
    while (len > 0 && xml_space((unsigned char)s[len - 1])) {
        len--;
    }
    if (len >= 12 && strncmp(s, "<![CDATA[", 9) == 0 && strncmp(s + len - 3, "]]>", 3) == 0) {
        s += 9;
        len -= 12;
    }

    char tmp[KK_RSS_TITLE_MAX * 2];
    size_t out = 0;
    bool in_tag = false;
    for (size_t i = 0; i < len && out + 1 < sizeof(tmp); i++) {
        char c = s[i];
        if (c == '<') {
            in_tag = true;
            continue;
        }
        if (c == '>') {
            in_tag = false;
            continue;
        }
        if (!in_tag) {
            tmp[out++] = c;
        }
    }
    tmp[out] = '\0';

    char decoded[KK_RSS_TITLE_MAX * 2];
    decode_entities(decoded, sizeof(decoded), tmp);
    copy_trimmed(dst, dst_size, decoded, strlen(decoded));
}

/* Extracts the text of <tag ...>...</tag> inside [start, end). */
static bool extract_element(const char *start, const char *end, const char *tag, char *dst, size_t dst_size)
{
    char open[32];
    snprintf(open, sizeof(open), "<%s", tag);
    const char *p = find_ci(start, (size_t)(end - start), open);
    if (!p) {
        return false;
    }
    const char *gt = memchr(p, '>', (size_t)(end - p));
    if (!gt) {
        return false;
    }
    char close[40];
    snprintf(close, sizeof(close), "</%s>", tag);
    const char *q = find_ci(gt + 1, (size_t)(end - gt - 1), close);
    if (!q) {
        return false;
    }
    clean_text(dst, dst_size, gt + 1, (size_t)(q - gt - 1));
    return dst[0] != '\0';
}

static bool extract_atom_link(const char *start, const char *end, char *dst, size_t dst_size)
{
    const char *p = find_ci(start, (size_t)(end - start), "<link");
    while (p && p < end) {
        const char *gt = memchr(p, '>', (size_t)(end - p));
        if (!gt) {
            return false;
        }
        const char *href = find_ci(p, (size_t)(gt - p), "href=");
        if (href) {
            const char *v = href + 5;
            char quote = (*v == '"' || *v == '\'') ? *v : 0;
            if (quote) {
                v++;
                const char *close = memchr(v, quote, (size_t)(end - v));
                if (close) {
                    copy_trimmed(dst, dst_size, v, (size_t)(close - v));
                    return dst[0] != '\0';
                }
            }
        }
        p = find_ci(gt + 1, (size_t)(end - gt - 1), "<link");
    }
    return false;
}

uint32_t kk_rss_hash(const char *text)
{
    uint32_t h = 2166136261u;
    for (const unsigned char *p = (const unsigned char *)text; p && *p; p++) {
        h ^= *p;
        h *= 16777619u;
    }
    return h;
}

static const char *skip_xml_misc(const char *p, const char *end)
{
    while (p < end) {
        if (xml_space((unsigned char)*p)) {
            p++;
            continue;
        }
        size_t len = (size_t)(end - p);
        const char *terminator = NULL;
        if (len >= 2 && memcmp(p, "<?", 2) == 0) {
            terminator = "?>";
        } else if (len >= 4 && memcmp(p, "<!--", 4) == 0) {
            terminator = "-->";
        }
        if (!terminator) {
            break;
        }
        const char *close = find_ci(p + 2, len - 2, terminator);
        if (!close) {
            return p;
        }
        p = close + strlen(terminator);
    }
    return p;
}

static const char *find_open_tag(const char *p, const char *end, const char *name)
{
    size_t len = strlen(name);
    while ((p = find_ci(p, (size_t)(end - p), name))) {
        const char *after = p + len;
        if (after < end && (*after == '>' || *after == '/' || xml_space((unsigned char)*after))) {
            return p;
        }
        p = after;
    }
    return NULL;
}

int kk_rss_parse(const char *xml, size_t len, kk_rss_item_t *out, int max, const char *source)
{
    if (!xml || !out || max <= 0) {
        return -1;
    }
    const char *end = xml + len;
    if (len >= 3 && memcmp(xml, "\xef\xbb\xbf", 3) == 0) {
        xml += 3;
    }
    const char *root = skip_xml_misc(xml, end);
    const char *close_tag = NULL;
    bool atom = false;
    if (find_open_tag(root, end, "<rss") == root) {
        close_tag = "</rss>";
    } else if (find_open_tag(root, end, "<feed") == root) {
        close_tag = "</feed>";
        atom = true;
    } else if (find_open_tag(root, end, "<rdf:RDF") == root) {
        close_tag = "</rdf:RDF>";
    } else {
        return -1;
    }
    const char *open_end = memchr(root, '>', (size_t)(end - root));
    if (!open_end) {
        return -1;
    }
    if (open_end[-1] == '/') {
        return skip_xml_misc(open_end + 1, end) == end ? 0 : -1;
    }
    const char *cursor = open_end + 1;
    const char *root_end = find_ci(cursor, (size_t)(end - cursor), close_tag);
    if (!root_end || skip_xml_misc(root_end + strlen(close_tag), end) != end) {
        return -1;
    }
    end = root_end;
    const char *item_tag = atom ? "<entry" : "<item";
    const char *item_close = atom ? "</entry>" : "</item>";
    size_t close_len = strlen(item_close);
    int count = 0;

    while (count < max && cursor < end) {
        const char *block = find_open_tag(cursor, end, item_tag);
        if (!block) {
            break;
        }
        const char *block_end = find_ci(block, (size_t)(end - block), item_close);
        if (!block_end) {
            return -1;
        }

        char title[KK_RSS_TITLE_MAX + 1] = {0};
        char link[KK_RSS_LINK_MAX + 1] = {0};
        char id[KK_RSS_LINK_MAX + 1] = {0};

        extract_element(block, block_end, "title", title, sizeof(title));
        if (!atom) {
            extract_element(block, block_end, "link", link, sizeof(link));
        } else {
            extract_atom_link(block, block_end, link, sizeof(link));
        }
        if (!extract_element(block, block_end, atom ? "id" : "guid", id, sizeof(id))) {
            id[0] = '\0';
        }

        if (title[0]) {
            kk_rss_item_t *it = &out[count];
            memset(it, 0, sizeof(*it));
            copy_cstr(it->title, sizeof(it->title), title);
            copy_cstr(it->link, sizeof(it->link), link);
            if (source) {
                copy_cstr(it->source, sizeof(it->source), source);
            }
            const char *key = id[0] ? id : (link[0] ? link : title);
            it->hash = kk_rss_hash(key);
            it->published = 0;
            count++;
        }

        cursor = block_end + close_len;
    }
    return count;
}
