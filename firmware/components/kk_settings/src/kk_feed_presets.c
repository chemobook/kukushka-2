#include "kk_settings.h"

#include <string.h>

typedef struct {
    const char *code;
    const char *label;
    kk_feed_preset_t sources[KK_FEEDS_MAX];
} feed_catalog_t;

static const feed_catalog_t CATALOG[KK_FEED_PROFILE_COUNT] = {
    [KK_FEEDS_EN] = {"en", "English", {
        {"BBC News", "https://feeds.bbci.co.uk/news/world/rss.xml"},
        {"The Guardian", "https://www.theguardian.com/world/rss"},
        {"NPR", "https://feeds.npr.org/1001/rss.xml"},
        {"Al Jazeera", "https://www.aljazeera.com/xml/rss/all.xml"},
        {"ABC News", "https://abcnews.com/abcnews/topstories"},
    }},
    [KK_FEEDS_RU] = {"ru", "Русский", {
        {"Lenta.ru", "https://lenta.ru/rss"},
        {"Интерфакс", "https://www.interfax.ru/rss"},
        {"Коммерсантъ — Главное", "https://www.kommersant.ru/rss/main.xml"},
        {"Meduza — Новости", "https://meduza.io/rss/news"},
        {"РИА Новости", "https://ria.ru/export/rss2/archive/index.xml"},
    }},
    [KK_FEEDS_ZH] = {"zh-Hans", "中文", {
        {"BBC 新闻中文", "https://feeds.bbci.co.uk/zhongwen/trad/rss.xml"},
        {"纽约时报中文网", "https://cn.nytimes.com/rss/"},
        {"RFI 法广", "https://www.rfi.fr/cn/rss"},
        {"中国新闻网", "https://www.chinanews.com.cn/rss/scroll-news.xml"},
        {"中央社 CNA", "https://rss.cna.com.tw/rsscna/rss/intworld.xml"},
    }},
    [KK_FEEDS_DE] = {"de", "Deutsch", {
        {"tagesschau", "https://www.tagesschau.de/index~rss2.xml"},
        {"DER SPIEGEL", "https://www.spiegel.de/schlagzeilen/index.rss"},
        {"DW Deutsch", "https://rss.dw.com/rdf/rss-de-all"},
        {"ZEIT ONLINE", "https://newsfeed.zeit.de/index"},
        {"Deutschlandfunk", "https://www.deutschlandfunk.de/nachrichten-100.rss"},
    }},
    [KK_FEEDS_FIL] = {"fil", "Filipino", {
        {"Bandera", "https://bandera.inquirer.net/feed"},
        {"Bulgar", "https://www.bulgaronline.com/blog-feed.xml"},
        {"Saksi Ngayon", "https://saksingayon.com/feed/"},
        {"Radyo Pilipinas", "https://radyopilipinas.ph/feed/"},
        {"Pinoy Weekly", "https://pinoyweekly.org/feed/"},
    }},
    [KK_FEEDS_EXISTING] = {"existing", "Previously saved", {{NULL, NULL}}},
};

const char *kk_feed_profile_code(int profile)
{
    return CATALOG[profile].code;
}

const char *kk_feed_profile_label(int profile)
{
    return CATALOG[profile].label;
}

int kk_feed_profile_find(const char *code)
{
    for (int i = 0; i < KK_FEED_PROFILE_COUNT; i++) {
        if (strcmp(CATALOG[i].code, code) == 0) {
            return i;
        }
    }
    return -1;
}

const kk_feed_preset_t *kk_feed_presets(int profile)
{
    return CATALOG[profile].sources;
}
