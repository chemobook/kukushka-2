// Kukushka 2.0 — local development mock server.
// Serves firmware/web and a stateful mock of docs/API_WEB.md on http://127.0.0.1:8787
// Usage: node tools/web_mock_server.mjs
//   KK_SETUP_NEEDED=1 node tools/web_mock_server.mjs   # start in first-run AP mode
//   KK_ADMIN_PASSWORD=secret node tools/web_mock_server.mjs  # change the admin password
//   PORT=8788 node tools/web_mock_server.mjs
//
// The API mirrors the firmware security model: every /api/v1 route needs HTTP
// Basic auth (any username, password = admin password) except GET health and
// GET version, plus the first-run wizard calls while the device is unprovisioned
// and in AP/offline mode. Static files are always public.

import crypto from 'node:crypto';
import http from 'node:http';
import fs from 'node:fs/promises';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const __dirname = path.dirname(fileURLToPath(import.meta.url));
const WEB_ROOT = path.resolve(__dirname, '..', 'firmware', 'web');
const PORT = Number(process.env.PORT || 8787);
const HOST = process.env.HOST || '127.0.0.1';
const FRESH = process.env.KK_SETUP_NEEDED === '1';
const ADMIN_PASSWORD_DEFAULT = process.env.KK_ADMIN_PASSWORD || 'kukushka';
let adminPassword = ADMIN_PASSWORD_DEFAULT;

const LANGUAGES = {
  default: 'en',
  items: [
    { code: 'en', name: 'English' },
    { code: 'ru', name: 'Русский' },
    { code: 'de', name: 'Deutsch' },
    { code: 'zh-Hans', name: '简体中文' },
    { code: 'es', name: 'Español' },
    { code: 'fil', name: 'Filipino' }
  ]
};

const TIMEZONES = [
  { id: 'UTC', label: 'UTC', offset_min: 0, offset: 'UTC+0' },
  { id: 'Europe/London', label: 'London', offset_min: 0, offset: 'UTC+0' },
  { id: 'Europe/Berlin', label: 'Berlin', offset_min: 60, offset: 'UTC+1' },
  { id: 'Europe/Paris', label: 'Paris', offset_min: 60, offset: 'UTC+1' },
  { id: 'Europe/Moscow', label: 'Moscow', offset_min: 180, offset: 'UTC+3' },
  { id: 'Europe/Kyiv', label: 'Kyiv', offset_min: 120, offset: 'UTC+2' },
  { id: 'Asia/Tbilisi', label: 'Tbilisi', offset_min: 240, offset: 'UTC+4' },
  { id: 'Asia/Almaty', label: 'Almaty', offset_min: 300, offset: 'UTC+5' },
  { id: 'Asia/Tokyo', label: 'Tokyo', offset_min: 540, offset: 'UTC+9' },
  { id: 'Asia/Shanghai', label: 'Shanghai', offset_min: 480, offset: 'UTC+8' },
  { id: 'Asia/Singapore', label: 'Singapore', offset_min: 480, offset: 'UTC+8' },
  { id: 'Asia/Manila', label: 'Manila', offset_min: 480, offset: 'UTC+8' },
  { id: 'America/New_York', label: 'New York', offset_min: -300, offset: 'UTC−5' },
  { id: 'America/Los_Angeles', label: 'Los Angeles', offset_min: -480, offset: 'UTC−8' },
  { id: 'America/Sao_Paulo', label: 'São Paulo', offset_min: -180, offset: 'UTC−3' },
  { id: 'Australia/Sydney', label: 'Sydney', offset_min: 600, offset: 'UTC+10' }
];

const THEMES = {
  crimson: { bg: '#000000', panel: '#141414', digits: '#FF6B5B', text: '#F2F2F2', muted: '#8E8E93', accent: '#FF6B5B', line: '#2A2A2A' },
  amber: { bg: '#000000', panel: '#141414', digits: '#FFB340', text: '#F2F2F2', muted: '#8E8E93', accent: '#FFB340', line: '#2A2A2A' },
  matrix: { bg: '#000000', panel: '#141414', digits: '#5EE6A0', text: '#F2F2F2', muted: '#8E8E93', accent: '#5EE6A0', line: '#2A2A2A' },
  ice: { bg: '#000000', panel: '#141414', digits: '#7CC8FF', text: '#F2F2F2', muted: '#8E8E93', accent: '#7CC8FF', line: '#2A2A2A' },
  'red-led': { bg: '#000000', panel: '#141414', digits: '#FF3B30', text: '#F2F2F2', muted: '#8E8E93', accent: '#FF3B30', line: '#2A2A2A' },
  mono: { bg: '#000000', panel: '#141414', digits: '#F5F5F5', text: '#F2F2F2', muted: '#8E8E93', accent: '#BDBDBD', line: '#2A2A2A' }
};

const AP = { ssid: 'Kukushka-1A2B', password: 'a1b2c3d4', ip: '192.168.4.1' };

let config = {
  device_name: 'Kukushka',
  lang: 'en',
  tz: 'Europe/Moscow',
  brightness: 70,
  theme: 'crimson',
  clock_format: 24,
  show_seconds: false,
  show_date: true,
  chime_enabled: true,
  chime_volume: 45,
  chime_sound: 'six-pips',
  ap_always: false
};

let setupNeeded = FRESH;
let setupCompleted = !FRESH;
let wifi = FRESH
  ? { mode: 'apsta', state: 'ap', ssid: null, ip: null, rssi: null }
  : { mode: 'apsta', state: 'connected', ssid: 'Home', ip: '192.168.1.50', rssi: -62 };
wifi.ap_ssid = AP.ssid;
wifi.ap_password = AP.password;
wifi.ap_ip = AP.ip;
wifi.ap_clients = 1;
wifi.join_pending = false;
wifi.join_error = '';

let alarms = [
  { id: 1, hour: 7, minute: 30, days: [1, 2, 3, 4, 5], label: 'Wake', enabled: true, snooze_min: 5, melody: 0, one_shot: false },
  { id: 2, hour: 9, minute: 0, days: [0, 6], label: 'Weekend run', enabled: false, snooze_min: 10, melody: 1, one_shot: false },
  { id: 3, hour: 18, minute: 45, days: [], label: 'Call home', enabled: true, snooze_min: 5, melody: 2, one_shot: true }
];
let nextId = 4;
let ringing = null;
let networks = [
  { ssid: 'Home', rssi: -50, auth: true, channel: 6 },
  { ssid: 'Neighbour_2G', rssi: -67, auth: true, channel: 11 },
  { ssid: 'Cafe_Free', rssi: -74, auth: false, channel: 1 },
];
let scanBusy = false;
let connectTimer = null;
let bootAt = Date.now();
let uptimeBase = 412;
let clockOffset = 0;

const FEED_PRESETS = [
  ["en", "English", [
    ["BBC News", "https://feeds.bbci.co.uk/news/world/rss.xml"],
    ["The Guardian", "https://www.theguardian.com/world/rss"],
    ["NPR", "https://feeds.npr.org/1001/rss.xml"],
    ["Al Jazeera", "https://www.aljazeera.com/xml/rss/all.xml"],
    ["ABC News", "https://abcnews.com/abcnews/topstories"],
  ]],
  ["ru", "Русский", [
    ["Lenta.ru", "https://lenta.ru/rss"],
    ["Интерфакс", "https://www.interfax.ru/rss"],
    ["Коммерсантъ — Главное", "https://www.kommersant.ru/rss/main.xml"],
    ["Meduza — Новости", "https://meduza.io/rss/news"],
    ["РИА Новости", "https://ria.ru/export/rss2/archive/index.xml"],
  ]],
  ["zh-Hans", "中文", [
    ["BBC 新闻中文", "https://feeds.bbci.co.uk/zhongwen/trad/rss.xml"],
    ["纽约时报中文网", "https://cn.nytimes.com/rss/"],
    ["RFI 法广", "https://www.rfi.fr/cn/rss"],
    ["中国新闻网", "https://www.chinanews.com.cn/rss/scroll-news.xml"],
    ["中央社 CNA", "https://rss.cna.com.tw/rsscna/rss/intworld.xml"],
  ]],
  ["de", "Deutsch", [
    ["tagesschau", "https://www.tagesschau.de/index~rss2.xml"],
    ["DER SPIEGEL", "https://www.spiegel.de/schlagzeilen/index.rss"],
    ["DW Deutsch", "https://rss.dw.com/rdf/rss-de-all"],
    ["ZEIT ONLINE", "https://newsfeed.zeit.de/index"],
    ["Deutschlandfunk", "https://www.deutschlandfunk.de/nachrichten-100.rss"],
  ]],
  ["fil", "Filipino", [
    ["Bandera", "https://bandera.inquirer.net/feed"],
    ["Bulgar", "https://www.bulgaronline.com/blog-feed.xml"],
    ["Saksi Ngayon", "https://saksingayon.com/feed/"],
    ["Radyo Pilipinas", "https://radyopilipinas.ph/feed/"],
    ["Pinoy Weekly", "https://pinoyweekly.org/feed/"],
  ]],
];
const buildFeedProfiles = () => FEED_PRESETS.map(([id, label, presets]) => ({
  id, label, feeds: presets.map(([preset_name, preset_url]) => ({
    url: preset_url, enabled: true, preset_name, preset_url
  }))
}));

const DEFAULT_CONTENT_CONFIG = () => ({
  news: {
    profile: 'en',
    profiles: buildFeedProfiles(),
    feeds: buildFeedProfiles()[0].feeds.map(({url, enabled}) => ({url, enabled})),
    keywords: '',
    stopwords: '',
    interval_min: 48
  },
  weather: { city: 'Tbilisi', lat: 41.6934, lon: 44.8015, units: 'metric', interval_min: 30 },
  fx: { base: 'USD', pairs: ['EUR', 'CNY', 'GEL'], interval_min: 60 },
  ticker: { enabled: true, speed: 65, first_speed: 130, passes: 2, gap_s: 0 }
});

const NEWS_SEED = [
  { title: 'Tbilisi approves night bus network for the old town', source: 'Tbilisi Post', link: 'https://example.com/tbilisi-night-bus', ago: 420 },
  { title: 'Museum of Modern Art opens a new wing this weekend', source: 'Civil.ge', link: 'https://example.com/moma-wing', ago: 900 },
  { title: 'Mountain road reopens after two days of snow', source: 'Caucasus Live', link: 'https://example.com/mountain-road', ago: 1500 },
  { title: 'Researchers map a warmer winter across the region', source: 'Reuters', link: 'https://example.com/winter-map', ago: 2400 },
  { title: 'A small browser engine ships its first stable release', source: 'Hacker News', link: 'https://example.com/engine-release', ago: 3300 },
  { title: 'Local bakery wins the city sourdough prize', source: 'Tbilisi Post', link: 'https://example.com/sourdough', ago: 5100 }
];

const USD_RATES = { EUR: 0.9212, CNY: 7.25, GEL: 2.71, GBP: 0.79, JPY: 149.5, TRY: 34.2, RUB: 92.4, KZT: 520, USD: 1 };
const WMO_SHORT = {
  0: 'CLEAR', 1: 'MAINLY CLEAR', 2: 'PARTLY CLOUDY', 3: 'OVERCAST', 45: 'FOG', 48: 'RIME FOG',
  51: 'LIGHT DRIZZLE', 53: 'DRIZZLE', 55: 'DENSE DRIZZLE', 61: 'LIGHT RAIN', 63: 'RAIN',
  65: 'HEAVY RAIN', 71: 'LIGHT SNOW', 73: 'SNOW', 75: 'HEAVY SNOW', 80: 'SHOWERS',
  81: 'SHOWERS', 82: 'VIOLENT SHOWERS', 95: 'THUNDERSTORM'
};

let contentConfig = DEFAULT_CONTENT_CONFIG();
let contentBusy = false;
let contentBusyTimer = null;

function buildNews() {
  const now = Math.floor(Date.now() / 1000);
  return NEWS_SEED.map((n) => ({
    title: n.title, source: n.source, link: n.link, published: now - n.ago
  }));
}
function nextDate(offsetDays) {
  return new Date(Date.now() + offsetDays * 86400000).toISOString().slice(0, 10);
}
function buildWeather() {
  const units = contentConfig.weather.units === 'imperial' ? 'imperial' : 'metric';
  const metric = units === 'metric';
  return {
    valid: true,
    city: contentConfig.weather.city,
    lat: contentConfig.weather.lat,
    lon: contentConfig.weather.lon,
    units,
    temp: metric ? 5.2 : 41.4,
    feels: metric ? 3.1 : 37.6,
    humidity: 81,
    wind_kmh: 12.0,
    code: 3,
    updated: Math.floor(Date.now() / 1000),
    daily: [
      { date: nextDate(0), code: 3, tmax: metric ? 7.0 : 44.6, tmin: metric ? 1.0 : 33.8 },
      { date: nextDate(1), code: 61, tmax: metric ? 6.1 : 43.0, tmin: metric ? 2.2 : 36.0 },
      { date: nextDate(2), code: 2, tmax: metric ? 8.4 : 47.1, tmin: metric ? 1.7 : 35.1 }
    ]
  };
}
// Coins are priced in the base currency (BTC/USD), like the firmware does.
const COIN_USD = { BTC: 94071.3, ETH: 3412.5, SOL: 187.4, TON: 5.62, XRP: 2.31, BNB: 702.1, LTC: 104.8, TRX: 0.257, ADA: 0.98, DOT: 7.4, XLM: 0.41 };
function buildFx() {
  const base = contentConfig.fx.base;
  const baseRate = USD_RATES[base] || 1;
  const rates = contentConfig.fx.pairs.map((target, i) => {
    const sign = i % 2 === 0 ? 1 : -1;
    if (COIN_USD[target]) {
      const rate = COIN_USD[target] * baseRate;
      return { pair: `${target}/${base}`, rate: Number(rate.toPrecision(8)), change: Number((sign * rate * 0.012).toPrecision(4)) };
    }
    const rate = (USD_RATES[target] || 1) / baseRate;
    const change = sign * (0.0006 + i * 0.0004);
    return { pair: `${base}/${target}`, rate: Number(rate.toFixed(4)), change: Number(change.toFixed(4)) };
  });
  return { valid: true, base, updated: Math.floor(Date.now() / 1000), rates };
}

let contentData = { news: { updated: Math.floor(Date.now() / 1000), error: null, items: buildNews() }, weather: buildWeather(), fx: buildFx() };

function contentPayload() {
  return { busy: contentBusy, news: contentData.news, weather: contentData.weather, fx: contentData.fx };
}
function tickerText() {
  if (contentConfig.ticker.enabled === false) return 'TICKER OFF';
  const bits = [];
  const news = contentData.news;
  if (news && Array.isArray(news.items) && news.items.length) {
    const first = news.items[0];
    bits.push('NEWS ' + first.title + ' (' + first.source + ')');
  }
  const weather = contentData.weather;
  if (weather && weather.valid) {
    const deg = weather.units === 'imperial' ? 'F' : 'C';
    bits.push('WEATHER ' + weather.city + ' ' + Math.round(weather.temp) + deg + ' ' + (WMO_SHORT[weather.code] || ''));
  }
  const fx = contentData.fx;
  if (fx && fx.valid && Array.isArray(fx.rates) && fx.rates.length) {
    bits.push('FX ' + fx.rates.slice(0, 3).map((r) => r.pair + ' ' + Number(r.rate).toFixed(4)).join('  '));
  }
  return bits.join('  |  ');
}
function applyContentPatch(body) {
  const next = JSON.parse(JSON.stringify(contentConfig));
  if (body.news !== undefined) {
    if (!body.news || typeof body.news !== 'object') return 'news must be an object.';
    const n = body.news;
    const selected = next.news.profiles.find(p => p.id === (n.profile ?? next.news.profile));
    if (!selected) return 'Unknown news language.';
    next.news.profile = selected.id;
    if (n.feeds !== undefined) {
      if (!Array.isArray(n.feeds) || n.feeds.length > 5) return 'At most 5 feeds are allowed.';
      for (const f of n.feeds) {
        if (!f || typeof f.url !== 'string') return 'Each feed needs a url.';
        if (f.url.length > 190 || (f.url && !/^https?:\/\/[^/\s][^\s]*$/.test(f.url))) return 'Invalid feed URL.';
      }
      selected.feeds.forEach((feed, i) => {
        feed.url = n.feeds[i]?.url || '';
        feed.enabled = !!feed.url && n.feeds[i].enabled !== false;
      });
    }
    next.news.feeds = selected.feeds.filter(f => f.url).map(({url, enabled}) => ({url, enabled}));
    if (n.keywords !== undefined) {
      if (typeof n.keywords !== 'string' || n.keywords.length > 96) return 'Keywords must be ≤96 characters.';
      next.news.keywords = n.keywords;
    }
    if (n.stopwords !== undefined) {
      if (typeof n.stopwords !== 'string' || n.stopwords.length > 96) return 'Stopwords must be ≤96 characters.';
      next.news.stopwords = n.stopwords;
    }
    if (n.interval_min !== undefined) {
      if (!validTime(Number(n.interval_min), 5, 1440)) return 'News interval must be 5–1440 minutes.';
      next.news.interval_min = Number(n.interval_min);
    }
  }
  if (body.weather !== undefined) {
    if (!body.weather || typeof body.weather !== 'object') return 'weather must be an object.';
    const w = body.weather;
    if (w.city !== undefined) {
      if (typeof w.city !== 'string') return 'City must be a string.';
      next.weather.city = w.city;
    }
    if (w.lat !== undefined) {
      const v = Number(w.lat);
      if (!Number.isFinite(v) || v < -90 || v > 90) return 'Latitude must be −90…90.';
      next.weather.lat = v;
    }
    if (w.lon !== undefined) {
      const v = Number(w.lon);
      if (!Number.isFinite(v) || v < -180 || v > 180) return 'Longitude must be −180…180.';
      next.weather.lon = v;
    }
    if (w.units !== undefined) {
      if (w.units !== 'metric' && w.units !== 'imperial') return 'Units must be metric or imperial.';
      next.weather.units = w.units;
    }
    if (w.interval_min !== undefined) {
      if (!validTime(Number(w.interval_min), 5, 1440)) return 'Weather interval must be 5–1440 minutes.';
      next.weather.interval_min = Number(w.interval_min);
    }
  }
  if (body.fx !== undefined) {
    if (!body.fx || typeof body.fx !== 'object') return 'fx must be an object.';
    const f = body.fx;
    if (f.base !== undefined) {
      if (typeof f.base !== 'string' || !/^[A-Z]{3}$/.test(f.base)) return 'Base currency must be 3 uppercase Latin letters.';
      next.fx.base = f.base;
    }
    if (f.pairs !== undefined) {
      if (!Array.isArray(f.pairs) || f.pairs.length > 6) return 'At most 6 currency pairs are allowed.';
      for (const p of f.pairs) {
        if (typeof p !== 'string' || !/^[A-Z]{3}$/.test(p)) return 'Pairs must be 3 uppercase Latin letters.';
      }
      next.fx.pairs = [...f.pairs];
    }
    if (f.interval_min !== undefined) {
      if (!validTime(Number(f.interval_min), 5, 1440)) return 'Currency interval must be 5–1440 minutes.';
      next.fx.interval_min = Number(f.interval_min);
    }
  }
  if (body.ticker !== undefined) {
    if (!body.ticker || typeof body.ticker !== 'object') return 'ticker must be an object.';
    const t = body.ticker;
    if (t.enabled !== undefined) {
      if (typeof t.enabled !== 'boolean') return 'ticker.enabled must be boolean.';
      next.ticker.enabled = t.enabled;
    }
    for (const [key, min, max] of [["speed", 10, 120], ["first_speed", 10, 240], ["passes", 1, 5], ["gap_s", 0, 60]]) {
      if (t[key] === undefined) continue;
      if (!validTime(t[key], min, max)) return `Invalid ticker setting: ${key}`;
      next.ticker[key] = t[key];
    }
  }
  contentConfig = next;
  return null;
}
function startContentRefresh(what) {
  contentBusy = true;
  clearTimeout(contentBusyTimer);
  contentBusyTimer = setTimeout(() => {
    if (what === 'all' || what === 'news') contentData.news = { updated: Math.floor(Date.now() / 1000), error: null, items: buildNews() };
    if (what === 'all' || what === 'weather') contentData.weather = buildWeather();
    if (what === 'all' || what === 'fx') contentData.fx = buildFx();
    contentBusy = false;
  }, 800);
}

/* ------------------------------------------------------------------ */
/* time helpers (device-local time in config.tz)                       */
/* ------------------------------------------------------------------ */
function currentTime() {
  const epoch = Math.floor(Date.now() / 1000) + clockOffset;
  const date = new Date(epoch * 1000);
  const fmt = new Intl.DateTimeFormat('en-GB', {
    timeZone: config.tz, year: 'numeric', month: '2-digit', day: '2-digit',
    hour: '2-digit', minute: '2-digit', second: '2-digit', hourCycle: 'h23', weekday: 'short'
  });
  const parts = {};
  for (const p of fmt.formatToParts(date)) if (p.type !== 'literal') parts[p.type] = p.value;
  const weekday = { Sun: 0, Mon: 1, Tue: 2, Wed: 3, Thu: 4, Fri: 5, Sat: 6 }[parts.weekday] ?? 0;
  return {
    epoch,
    hour: Number(parts.hour),
    minute: Number(parts.minute),
    second: Number(parts.second),
    hhmm: `${parts.hour}:${parts.minute}`,
    hms: `${parts.hour}:${parts.minute}:${parts.second}`,
    date_iso: `${parts.year}-${parts.month}-${parts.day}`,
    weekday,
    weekdayShort: String(parts.weekday || '').toUpperCase(),
    monthShort: new Intl.DateTimeFormat('en-GB', { timeZone: config.tz, month: 'short' }).format(date).toUpperCase(),
    day: parts.day,
    tz: config.tz,
    synced: true
  };
}

function uptime() {
  return uptimeBase + Math.floor((Date.now() - bootAt) / 1000);
}

function nextAlarm() {
  const t = currentTime();
  const nowMin = t.hour * 60 + t.minute;
  let best = null;
  for (const a of alarms) {
    if (!a.enabled) continue;
    const days = Array.isArray(a.days) ? a.days : [];
    const once = !days.length || a.one_shot;
    const alarmMin = a.hour * 60 + a.minute;
    let offsetDays = null;
    if (once) {
      offsetDays = alarmMin > nowMin ? 0 : 1;
    } else {
      for (let off = 0; off <= 7; off++) {
        if (!days.includes((t.weekday + off) % 7)) continue;
        if (off === 0 && alarmMin <= nowMin) continue;
        offsetDays = off;
        break;
      }
    }
    if (offsetDays == null) continue;
    let inS = offsetDays * 86400 + (alarmMin - nowMin) * 60 - t.second;
    if (inS < 0) inS = 0;
    if (!best || inS < best.in_s) {
      best = { id: a.id, hour: a.hour, minute: a.minute, label: a.label, in_s: inS };
    }
  }
  return best;
}

function statusPayload(includeSecrets) {
  const t = currentTime();
  const sorted = alarms.slice().sort((a, b) => a.hour * 60 + a.minute - (b.hour * 60 + b.minute));
  const wifiPayload = { ...wifi };
  if (!includeSecrets) delete wifiPayload.ap_password;
  return {
    fw: '2.0.0',
    build: '2026-12-12',
    generation: '2.0',
    device_name: config.device_name,
    lang: config.lang,
    uptime_s: uptime(),
    heap_free: 183000 - (uptime() % 60) * 120,
    psram_free: 7340000 - (uptime() % 200) * 320,
    wifi: wifiPayload,
    time: {
      epoch: t.epoch, hhmm: t.hhmm, hms: t.hms, date_iso: t.date_iso,
      weekday: t.weekday, tz: t.tz, synced: true
    },
    alarms: { count: sorted.length, next: nextAlarm() },
    ringing,
    setup: { needed: setupNeeded, completed: setupCompleted }
  };
}

/* ------------------------------------------------------------------ */
/* 5x7 pixel font + RGB565 screen renderer                             */
/* ------------------------------------------------------------------ */
const GLYPHS = {
  ' ': ['00000', '00000', '00000', '00000', '00000', '00000', '00000'],
  A: ['01110', '10001', '10001', '11111', '10001', '10001', '10001'],
  B: ['11110', '10001', '10001', '11110', '10001', '10001', '11110'],
  C: ['01111', '10000', '10000', '10000', '10000', '10000', '01111'],
  D: ['11110', '10001', '10001', '10001', '10001', '10001', '11110'],
  E: ['11111', '10000', '10000', '11110', '10000', '10000', '11111'],
  F: ['11111', '10000', '10000', '11110', '10000', '10000', '10000'],
  G: ['01111', '10000', '10000', '10111', '10001', '10001', '01111'],
  H: ['10001', '10001', '10001', '11111', '10001', '10001', '10001'],
  I: ['11111', '00100', '00100', '00100', '00100', '00100', '11111'],
  J: ['00111', '00010', '00010', '00010', '00010', '10010', '01100'],
  K: ['10001', '10010', '10100', '11000', '10100', '10010', '10001'],
  L: ['10000', '10000', '10000', '10000', '10000', '10000', '11111'],
  M: ['10001', '11011', '10101', '10101', '10001', '10001', '10001'],
  N: ['10001', '11001', '10101', '10011', '10001', '10001', '10001'],
  O: ['01110', '10001', '10001', '10001', '10001', '10001', '01110'],
  P: ['11110', '10001', '10001', '11110', '10000', '10000', '10000'],
  Q: ['01110', '10001', '10001', '10001', '10101', '10011', '01101'],
  R: ['11110', '10001', '10001', '11110', '10100', '10010', '10001'],
  S: ['01111', '10000', '10000', '01110', '00001', '00001', '11110'],
  T: ['11111', '00100', '00100', '00100', '00100', '00100', '00100'],
  U: ['10001', '10001', '10001', '10001', '10001', '10001', '01110'],
  V: ['10001', '10001', '10001', '10001', '10001', '01010', '00100'],
  W: ['10001', '10001', '10001', '10101', '10101', '10101', '01010'],
  X: ['10001', '10001', '01010', '00100', '01010', '10001', '10001'],
  Y: ['10001', '10001', '01010', '00100', '00100', '00100', '00100'],
  Z: ['11111', '00001', '00010', '00100', '01000', '10000', '11111'],
  0: ['01110', '10001', '10011', '10101', '11001', '10001', '01110'],
  1: ['00100', '01100', '00100', '00100', '00100', '00100', '01110'],
  2: ['01110', '10001', '00001', '00010', '00100', '01000', '11111'],
  3: ['11111', '00010', '00100', '00010', '00001', '10001', '01110'],
  4: ['00010', '00110', '01010', '10010', '11111', '00010', '00010'],
  5: ['11111', '10000', '11110', '00001', '00001', '10001', '01110'],
  6: ['00110', '01000', '10000', '11110', '10001', '10001', '01110'],
  7: ['11111', '00001', '00010', '00100', '01000', '01000', '01000'],
  8: ['01110', '10001', '10001', '01110', '10001', '10001', '01110'],
  9: ['01110', '10001', '10001', '01111', '00001', '00010', '01100'],
  ':': ['00000', '00100', '00100', '00000', '00100', '00100', '00000'],
  '.': ['00000', '00000', '00000', '00000', '00000', '00100', '00100'],
  '-': ['00000', '00000', '00000', '11111', '00000', '00000', '00000'],
  '/': ['00001', '00010', '00010', '00100', '01000', '01000', '10000']
};

const SEGMENTS = {
  0: 'ABCDEF', 1: 'BC', 2: 'ABDEG', 3: 'ABCDG', 4: 'BCFG', 5: 'ACDFG',
  6: 'ACDEFG', 7: 'ABC', 8: 'ABCDEFG', 9: 'ABCDFG'
};

function hexToRgb(hex) {
  const h = hex.replace('#', '');
  return [parseInt(h.slice(0, 2), 16), parseInt(h.slice(2, 4), 16), parseInt(h.slice(4, 6), 16)];
}

function screenRenderer() {
  const width = 240, height = 135;
  const buf = Buffer.alloc(width * height * 2);
  const theme = THEMES[config.theme] || THEMES.crimson;
  const bg = hexToRgb(theme.bg);
  const accent = hexToRgb(theme.accent);
  const digits = hexToRgb(theme.digits);
  const text = hexToRgb(theme.text);
  const muted = hexToRgb(theme.muted);
  const dim = hexToRgb(theme.line);

  function px(x, y, c) {
    if (x < 0 || y < 0 || x >= width || y >= height) return;
    const v = ((c[0] >> 3) << 11) | ((c[1] >> 2) << 5) | (c[2] >> 3);
    buf.writeUInt16LE(v, (y * width + x) * 2);
  }
  function rect(x, y, w, h, c) {
    x = Math.round(x); y = Math.round(y); w = Math.round(w); h = Math.round(h);
    for (let yy = Math.max(0, y); yy < Math.min(height, y + h); yy++) {
      for (let xx = Math.max(0, x); xx < Math.min(width, x + w); xx++) px(xx, yy, c);
    }
  }
  function sanitize(t) {
    return String(t || '').toUpperCase().replace(/[^A-Z0-9 .:\/-]/g, ' ').replace(/\s+/g, ' ').trim();
  }
  function textWidth(s, scale, tracking) {
    if (!s.length) return 0;
    return s.length * 5 * scale + (s.length - 1) * tracking;
  }
  function drawText(value, x, y, scale, color, align = 'left', tracking = scale) {
    const s = sanitize(value);
    if (!s) return;
    const tw = textWidth(s, scale, tracking);
    if (align === 'center') x -= tw / 2;
    else if (align === 'right') x -= tw;
    for (let i = 0; i < s.length; i++) {
      const g = GLYPHS[s[i]] || GLYPHS[' '];
      for (let row = 0; row < 7; row++) {
        for (let col = 0; col < 5; col++) {
          if (g[row][col] !== '1') continue;
          rect(x + i * (5 * scale + tracking) + col * scale, y + row * scale, scale, scale, color);
        }
      }
    }
  }
  function drawDigit(digit, x, y, w, h, t) {
    const on = SEGMENTS[digit] || '';
    const arm = Math.floor((h - t * 3) / 2);
    if (on.includes('A')) rect(x + t, y, w - 2 * t, t, digits);
    if (on.includes('D')) rect(x + t, y + h - t, w - 2 * t, t, digits);
    if (on.includes('G')) rect(x + t, y + Math.round(h / 2) - Math.round(t / 2), w - 2 * t, t, digits);
    if (on.includes('F')) rect(x, y + t, t, arm, digits);
    if (on.includes('E')) rect(x, y + t + arm + t, t, arm, digits);
    if (on.includes('B')) rect(x + w - t, y + t, t, arm, digits);
    if (on.includes('C')) rect(x + w - t, y + t + arm + t, t, arm, digits);
  }

  rect(0, 0, width, height, bg);
  const t = currentTime();
  const deviceName = sanitize(config.device_name || 'Kukushka').slice(0, 12) || 'KUKUSHKA';
  drawText(deviceName, 8, 7, 1, text, 'left');
  if (config.show_date !== false) {
    drawText(`${t.weekdayShort} ${t.day} ${t.monthShort}`, 120, 7, 1, muted, 'center');
  }
  const netLabel = wifi.state === 'connected' ? 'WIFI' : wifi.state === 'connecting' ? 'JOIN' : 'AP';
  drawText(netLabel, 232, 7, 1, muted, 'right');
  rect(8, 20, width - 16, 1, dim);

  let hour = t.hour;
  if (Number(config.clock_format) === 12) hour = hour % 12 || 12;
  const hh = String(hour).padStart(2, '0');
  const mm = String(t.minute).padStart(2, '0');
  const ss = String(t.second).padStart(2, '0');
  const groups = [hh, mm];
  if (config.show_seconds) groups.push(ss);
  const dw = config.show_seconds ? 26 : 40;
  const dh = config.show_seconds ? 54 : 72;
  const digitGap = 4;
  const groupW = dw * 2 + digitGap;
  const colonW = 6;
  const gap = 6;
  const total = groups.length * groupW + (groups.length - 1) * (colonW + gap * 2);
  let x = Math.round((width - total) / 2);
  const y = config.show_seconds ? 40 : 30;
  for (let gi = 0; gi < groups.length; gi++) {
    const g = groups[gi];
    drawDigit(g[0], x, y, dw, dh, 7);
    drawDigit(g[1], x + dw + digitGap, y, dw, dh, 7);
    x += groupW;
    if (gi < groups.length - 1) {
      const dot = Math.max(5, Math.round(dh / 11));
      rect(x + gap, y + Math.round(dh * 0.28), dot, dot, digits);
      rect(x + gap, y + Math.round(dh * 0.64), dot, dot, digits);
      x += colonW + gap * 2;
    }
  }
  rect(8, 104, width - 16, 1, dim);

  const next = nextAlarm();
  let footer = '';
  if (ringing) footer = 'ALARM ' + (ringing.label || '');
  else if (next) footer = 'NEXT ' + String(next.hour).padStart(2, '0') + ':' + String(next.minute).padStart(2, '0') + ' ' + (next.label || '');
  else footer = 'NO ALARMS';
  drawText(footer.slice(0, 32), 8, 109, 1, ringing ? accent : muted, 'left');
  drawText(Number(config.clock_format) === 12 ? (t.hour >= 12 ? 'PM' : 'AM') : '24H', 232, 109, 1, dim, 'right');

  // Slice 2 ticker band along the bottom edge of the screen.
  rect(0, 118, width, height - 118, hexToRgb(theme.panel));
  rect(0, 118, width, 1, dim);
  const tick = tickerText();
  if (contentConfig.ticker.enabled !== false && tick && tick !== 'TICKER OFF') {
    const clean = sanitize(tick);
    const tw = textWidth(clean, 1, 1);
    const span = tw + 60;
    const speed = Number(contentConfig.ticker.speed) || 65;
    const offset = Math.floor((t.epoch * speed) % Math.max(span, 1));
    const start = 8 - offset;
    drawText(clean, start, 123, 1, accent, 'left');
    drawText(clean, start + span, 123, 1, accent, 'left');
  } else {
    drawText('TICKER OFF', 8, 123, 1, dim, 'left');
  }

  return buf;
}

/* ------------------------------------------------------------------ */
/* helpers                                                             */
/* ------------------------------------------------------------------ */
function sendJson(res, code, obj) {
  const body = Buffer.from(JSON.stringify(obj), 'utf8');
  res.writeHead(code, {
    'Content-Type': 'application/json; charset=utf-8',
    'Content-Length': body.length,
    'Cache-Control': 'no-store',
    'X-Content-Type-Options': 'nosniff'
  });
  res.end(body);
}
function fail(res, code, error, message) {
  sendJson(res, code, { error, message });
}

/* ------------------------------------------------------------------ */
/* auth (mirrors firmware/components/kk_web/src/kk_web.c)              */
/* ------------------------------------------------------------------ */
function basicPassword(req) {
  const header = req.headers.authorization || '';
  if (!/^basic\s+/i.test(header)) return null;
  let decoded;
  try {
    decoded = Buffer.from(header.slice(6).trim(), 'base64').toString('utf8');
  } catch (e) {
    return null;
  }
  const colon = decoded.indexOf(':');
  return colon >= 0 ? decoded.slice(colon + 1) : decoded;
}

function passwordMatches(candidate) {
  if (candidate == null) return false;
  const a = Buffer.from(candidate, 'utf8');
  const b = Buffer.from(adminPassword, 'utf8');
  if (a.length !== b.length) return false;
  return crypto.timingSafeEqual(a, b);
}

function authorized(req) {
  return passwordMatches(basicPassword(req));
}

/* First-run provisioning window: same rule as the firmware. */
function bootstrapWindowOpen() {
  return !setupCompleted && (wifi.state === 'ap' || wifi.state === 'offline');
}

/* Returns true when the request may proceed; otherwise answers 401. */
function guard(req, res, { bootstrap = false } = {}) {
  if (bootstrap && bootstrapWindowOpen()) return true;
  if (authorized(req)) return true;
  const body = Buffer.from(JSON.stringify({ error: 'unauthorized', message: 'admin password required' }));
  res.writeHead(401, {
    'Content-Type': 'application/json; charset=utf-8',
    'Content-Length': body.length,
    'Cache-Control': 'no-store'
  });
  res.end(body);
  return false;
}

function validAdminPassword(value) {
  if (typeof value !== 'string') return false;
  if (value.length < 8 || value.length > 16) return false;
  return /^[\x20-\x7e]+$/.test(value);
}

function pad2(n) { return String(n).padStart(2, '0'); }
function sleep(ms) { return new Promise((r) => setTimeout(r, ms)); }
function sortAlarms(list) {
  return list.slice().sort((a, b) => a.hour * 60 + a.minute - (b.hour * 60 + b.minute) || a.id - b.id);
}
function validTime(v, lo, hi) { return Number.isInteger(v) && v >= lo && v <= hi; }
function normalizeDays(v) {
  if (!Array.isArray(v)) return null;
  const days = [...new Set(v.map(Number).filter((d) => Number.isInteger(d) && d >= 0 && d <= 6))].sort((a, b) => a - b);
  return days;
}

async function readJson(req) {
  let raw = '';
  for await (const chunk of req) {
    raw += chunk;
    if (raw.length > 1024 * 1024) { const e = new Error('body too large'); e.tooLarge = true; throw e; }
  }
  try { return JSON.parse(raw || '{}'); }
  catch (e) { const err = new Error('bad_json'); err.badJson = true; throw err; }
}

function connectTo(ssid, { finishSetup = false, failJoin = false } = {}) {
  clearTimeout(connectTimer);
  const previous = { ...wifi };
  Object.assign(wifi, { state: 'connecting', ssid: null, ip: null, rssi: null,
    join_pending: true, join_error: '' });
  connectTimer = setTimeout(() => {
    if (failJoin) {
      Object.assign(wifi, previous, { join_pending: false, join_error: 'Could not join Wi-Fi. Check the password.' });
      return;
    }
    Object.assign(wifi, { state: 'connected', ssid, ip: '192.168.1.50',
      rssi: -58, mode: 'apsta', join_pending: false });
    if (finishSetup) {
      setupNeeded = false;
      setupCompleted = true;
    }
  }, 2200);
}

function resetFactory() {
  clearTimeout(connectTimer);
  adminPassword = ADMIN_PASSWORD_DEFAULT;
  config = {
    device_name: 'Kukushka', lang: 'en', tz: 'Europe/Moscow', brightness: 70,
    theme: 'crimson', clock_format: 24, clock_font: 0, show_seconds: false, show_date: true,
    chime_enabled: true, chime_volume: 45, chime_sound: 'six-pips', ap_always: false
  };
  alarms = [];
  nextId = 1;
  ringing = null;
  setupNeeded = true;
  setupCompleted = false;
  wifi.state = 'ap';
  wifi.ssid = null;
  wifi.ip = null;
  wifi.rssi = null;
  wifi.ap_clients = 1;
wifi.join_pending = false;
wifi.join_error = '';
  bootAt = Date.now();
  uptimeBase = 0;
  clearTimeout(contentBusyTimer);
  contentBusy = false;
  contentConfig = DEFAULT_CONTENT_CONFIG();
  contentData = {
    news: { updated: Math.floor(Date.now() / 1000), error: null, items: buildNews() },
    weather: buildWeather(),
    fx: buildFx()
  };
}

/* ------------------------------------------------------------------ */
/* API                                                                 */
/* ------------------------------------------------------------------ */
async function handleApi(req, res, url) {
  const p = url.pathname.replace(/\/+$/, '') || '/api/v1';
  const method = req.method || 'GET';

  /* Public bootstrap endpoints: liveness and firmware version only. */
  if (p === '/api/v1/health' && method === 'GET') return sendJson(res, 200, { ok: true });
  if (p === '/api/v1/version' && method === 'GET') {
    return sendJson(res, 200, { fw: '2.0.0', build: '2026-12-12', idf: '5.5.6', generation: '2.0' });
  }

  /* The three first-run wizard calls are the only anonymous API exception,
   * and only while the device is unprovisioned and in AP/offline mode. */
  const bootstrapCall =
    (p === '/api/v1/setup' && method === 'GET') ||
    (p === '/api/v1/wifi/scan' && method === 'POST') ||
    (p === '/api/v1/setup/complete' && method === 'POST');
  if (!guard(req, res, { bootstrap: bootstrapCall })) return;

  if (p === '/api/v1/status' && method === 'GET') return sendJson(res, 200, statusPayload(authorized(req)));
  if (p === '/api/v1/languages' && method === 'GET') return sendJson(res, 200, LANGUAGES);
  if (p === '/api/v1/timezones' && method === 'GET') return sendJson(res, 200, { items: TIMEZONES });
  if (p === '/api/v1/setup' && method === 'GET') {
    const authed = authorized(req);
    return sendJson(res, 200, {
      needed: setupNeeded,
      completed: setupCompleted,
      ap_ssid: AP.ssid,
      ...(authed ? { ap_password: AP.password } : {}),
      ap_ip: AP.ip,
      url: `http://${AP.ip}/setup`,
      steps: ['language', 'device', 'wifi', 'timezone']
    });
  }

  if (p === '/api/v1/admin/password' && method === 'POST') {
    let body;
    try { body = await readJson(req); } catch (e) { return fail(res, 400, 'bad_json', 'Body must be valid JSON.'); }
    if (!passwordMatches(body.current)) return fail(res, 403, 'wrong_password', 'Current password is wrong.');
    if (!validAdminPassword(body.new)) return fail(res, 400, 'invalid_value', 'New password must be 8–16 printable characters.');
    adminPassword = body.new;
    console.log('  admin password changed via the API');
    return sendJson(res, 200, { ok: true });
  }

  if (p === '/api/v1/config' && method === 'GET') return sendJson(res, 200, config);
  if (p === '/api/v1/config' && method === 'PATCH') {
    let body;
    try { body = await readJson(req); } catch (e) {
      return fail(res, 400, e.badJson ? 'bad_json' : 'bad_json', 'Body must be valid JSON.');
    }
    const next = { ...config };
    if ('lang' in body) {
      if (!LANGUAGES.items.some((l) => l.code === body.lang)) return fail(res, 400, 'invalid_value', 'Unknown language code.');
      next.lang = body.lang;
    }
    if ('tz' in body) {
      if (!TIMEZONES.some((t) => t.id === body.tz)) return fail(res, 400, 'invalid_value', 'Unknown timezone.');
      next.tz = body.tz;
    }
    if ('brightness' in body) {
      if (!validTime(Number(body.brightness), 0, 100)) return fail(res, 400, 'invalid_value', 'Brightness must be 0–100.');
      next.brightness = Number(body.brightness);
    }
    if ('theme' in body) {
      if (!Object.hasOwn(THEMES, body.theme)) return fail(res, 400, 'invalid_value', 'Unknown theme.');
      next.theme = body.theme;
    }
    if ('clock_format' in body) {
      if (![12, 24].includes(Number(body.clock_format))) return fail(res, 400, 'invalid_value', 'Clock format must be 12 or 24.');
      next.clock_format = Number(body.clock_format);
    }
    if ('clock_font' in body) {
      if (![0, 1, 2, 3].includes(Number(body.clock_font))) return fail(res, 400, 'invalid_value', 'Clock font must be between 0 and 3.');
      next.clock_font = Number(body.clock_font);
    }
    if ('show_seconds' in body) next.show_seconds = !!body.show_seconds;
    if ('show_date' in body) next.show_date = !!body.show_date;
    if ('chime_enabled' in body) {
      if (typeof body.chime_enabled !== 'boolean') return fail(res, 400, 'invalid_value', 'chime_enabled must be boolean.');
      next.chime_enabled = body.chime_enabled;
    }
    if ('chime_volume' in body) {
      if (!validTime(Number(body.chime_volume), 0, 100)) return fail(res, 400, 'invalid_value', 'chime_volume must be 0–100.');
      next.chime_volume = Number(body.chime_volume);
    }
    if ('device_name' in body) {
      const name = String(body.device_name || '').trim();
      if (!name || name.length > 32) return fail(res, 400, 'invalid_value', 'Device name must be 1–32 characters.');
      next.device_name = name;
    }
    if ('ap_always' in body) next.ap_always = !!body.ap_always;
    config = next;
    return sendJson(res, 200, config);
  }

  if (p === '/api/v1/wifi/networks' && method === 'GET') return sendJson(res, 200, { networks });
  if (p === '/api/v1/wifi/scan' && method === 'POST') {
    if (scanBusy) return fail(res, 409, 'wifi_scan_busy', 'A Wi-Fi scan is already running.');
    scanBusy = true;
    await sleep(650);
    scanBusy = false;
    const merged = new Map();
    for (const n of networks) if (!merged.has(n.ssid) || merged.get(n.ssid).rssi < n.rssi) merged.set(n.ssid, n);
    networks = [...merged.values()].sort((a, b) => b.rssi - a.rssi);
    return sendJson(res, 200, { networks });
  }
  if (p === '/api/v1/wifi/connect' && method === 'POST') {
    let body;
    try { body = await readJson(req); } catch (e) { return fail(res, 400, 'bad_json', 'Body must be valid JSON.'); }
    const ssid = String(body.ssid || '').trim();
    if (!ssid) return fail(res, 400, 'invalid_value', 'SSID is required.');
    if (wifi.join_pending) return fail(res, 409, 'wifi_connect_pending', 'Wait for the current Wi-Fi attempt.');
    connectTo(ssid, { failJoin: body.password === 'fail' });
    return sendJson(res, 200, { ok: true, state: 'connecting' });
  }
  if (p === '/api/v1/wifi/disconnect' && method === 'POST') {
    clearTimeout(connectTimer);
    wifi.state = 'ap';
    wifi.join_pending = false;
    wifi.join_error = '';
    wifi.ssid = null;
    wifi.ip = null;
    wifi.rssi = null;
    return sendJson(res, 200, { ok: true, state: 'ap' });
  }

  if (p === '/api/v1/chime/test' && method === 'POST') {
    return sendJson(res, 200, { ok: true, sound: 'six-pips' });
  }

  if (p === '/api/v1/content' && method === 'GET') return sendJson(res, 200, contentPayload());
  if (p === '/api/v1/content/config' && method === 'GET') return sendJson(res, 200, contentConfig);
  if (p === '/api/v1/content/config' && method === 'PATCH') {
    let body;
    try { body = await readJson(req); } catch (e) { return fail(res, 400, 'bad_json', 'Body must be valid JSON.'); }
    const err = applyContentPatch(body);
    if (err) return fail(res, 400, 'invalid_value', err);
    return sendJson(res, 200, contentConfig);
  }
  if (p === '/api/v1/content/refresh' && method === 'POST') {
    let body;
    try { body = await readJson(req); } catch (e) { return fail(res, 400, 'bad_json', 'Body must be valid JSON.'); }
    const what = String(body.what || 'all');
    if (!['all', 'news', 'weather', 'fx'].includes(what)) return fail(res, 400, 'invalid_value', 'what must be all, news, weather or fx.');
    startContentRefresh(what);
    return sendJson(res, 200, { ok: true });
  }

  if (p === '/api/v1/alarms' && method === 'GET') return sendJson(res, 200, { alarms: sortAlarms(alarms) });
  if (p === '/api/v1/alarms' && method === 'POST') {
    let body;
    try { body = await readJson(req); } catch (e) { return fail(res, 400, 'bad_json', 'Body must be valid JSON.'); }
    if (alarms.length >= 16) return fail(res, 409, 'alarm_limit', 'The clock supports at most 16 alarms.');
    const built = validateAlarmBody(body, null);
    if (built.error) return fail(res, 400, 'invalid_value', built.error);
    const alarm = { id: nextId, ...built.alarm };
    nextId = nextId >= 255 ? 1 : nextId + 1;
    alarms.push(alarm);
    return sendJson(res, 201, alarm);
  }
  const alarmMatch = p.match(/^\/api\/v1\/alarms\/(\d+)(?:\/(test|snooze|stop))?$/);
  if (alarmMatch) {
    const id = Number(alarmMatch[1]);
    const action = alarmMatch[2];
    const alarm = alarms.find((a) => a.id === id);
    if (!alarm) return fail(res, 404, 'not_found', 'No alarm with this id.');
    if (!action && method === 'PATCH') {
      let body;
      try { body = await readJson(req); } catch (e) { return fail(res, 400, 'bad_json', 'Body must be valid JSON.'); }
      const built = validateAlarmBody({ ...alarm, ...body }, alarm);
      if (built.error) return fail(res, 400, 'invalid_value', built.error);
      Object.assign(alarm, built.alarm);
      return sendJson(res, 200, alarm);
    }
    if (!action && method === 'DELETE') {
      alarms = alarms.filter((a) => a.id !== id);
      return sendJson(res, 200, { ok: true });
    }
    if (action === 'test' && method === 'POST') {
      ringing = { alarm_id: alarm.id, label: alarm.label || 'Alarm', snoozed: false };
      return sendJson(res, 200, { ok: true });
    }
    if (action === 'snooze' && method === 'POST') {
      let minutes = 5;
      try { const body = await readJson(req); if (body && body.minutes != null) minutes = Number(body.minutes); } catch (e) {}
      if (!validTime(minutes, 1, 30)) return fail(res, 400, 'invalid_value', 'Snooze must be 1–30 minutes.');
      ringing = null;
      return sendJson(res, 200, { ok: true });
    }
    if (action === 'stop' && method === 'POST') {
      ringing = null;
      return sendJson(res, 200, { ok: true });
    }
  }
  if (p === '/api/v1/alarms/stop' && method === 'POST') {
    ringing = null;
    return sendJson(res, 200, { ok: true });
  }

  if (p === '/api/v1/clock' && method === 'POST') {
    let body;
    try { body = await readJson(req); } catch (e) { return fail(res, 400, 'bad_json', 'Body must be valid JSON.'); }
    if (!Number.isFinite(Number(body.epoch))) return fail(res, 400, 'invalid_value', 'epoch must be a number.');
    clockOffset = Number(body.epoch) - Math.floor(Date.now() / 1000);
    return sendJson(res, 200, { ok: true });
  }

  if (p === '/api/v1/setup/complete' && method === 'POST') {
    let body;
    try { body = await readJson(req); } catch (e) { return fail(res, 400, 'bad_json', 'Body must be valid JSON.'); }
    if (!LANGUAGES.items.some((l) => l.code === body.lang)) return fail(res, 400, 'invalid_value', 'Unknown language code.');
    if (!TIMEZONES.some((t) => t.id === body.tz)) return fail(res, 400, 'invalid_value', 'Unknown timezone.');
    const name = String(body.device_name || '').trim();
    if (!name || name.length > 32) return fail(res, 400, 'invalid_value', 'Device name must be 1–32 characters.');
    config = { ...config, lang: body.lang, tz: body.tz, device_name: name };
    if (wifi.join_pending) return fail(res, 409, 'wifi_connect_pending', 'Wait for the current Wi-Fi attempt.');
    if (body.wifi && body.wifi.ssid) {
      connectTo(String(body.wifi.ssid), { finishSetup: true, failJoin: body.wifi.password === 'fail' });
      return sendJson(res, 200, { ok: true, state: 'connecting', ip: null });
    }
    setupNeeded = false;
    setupCompleted = true;
    clearTimeout(connectTimer);
    wifi.state = 'ap';
    wifi.join_pending = false;
    wifi.join_error = '';
    wifi.ssid = null;
    wifi.ip = null;
    wifi.rssi = null;
    return sendJson(res, 200, { ok: true, state: 'ap' });
  }

  if (p === '/api/v1/reboot' && method === 'POST') {
    bootAt = Date.now();
    uptimeBase = 0;
    ringing = null;
    return sendJson(res, 200, { ok: true });
  }
  if (p === '/api/v1/factory_reset' && method === 'POST') {
    resetFactory();
    return sendJson(res, 200, { ok: true });
  }

  return fail(res, 404, 'not_found', 'No such API endpoint.');
}

function validateAlarmBody(body, existing) {
  const src = existing ? { ...existing, ...body } : body;
  const alarm = {
    hour: Number(src.hour),
    minute: Number(src.minute),
    days: normalizeDays(src.days == null ? [] : src.days),
    label: String(src.label == null ? '' : src.label).trim().slice(0, 24),
    enabled: src.enabled !== false,
    snooze_min: Number(src.snooze_min == null ? 5 : src.snooze_min),
    melody: Number(src.melody == null ? 0 : src.melody)
  };
  if (!validTime(alarm.hour, 0, 23)) return { error: 'Hour must be 0–23.' };
  if (!validTime(alarm.minute, 0, 59)) return { error: 'Minute must be 0–59.' };
  if (!alarm.days) return { error: 'days must be an array of weekdays 0–6.' };
  if (!validTime(alarm.snooze_min, 1, 30)) return { error: 'Snooze must be 1–30 minutes.' };
  if (!validTime(alarm.melody, 0, 2)) return { error: 'Melody must be 0–2.' };
  alarm.one_shot = alarm.days.length === 0;
  return { alarm };
}

/* ------------------------------------------------------------------ */
/* static files                                                        */
/* ------------------------------------------------------------------ */
const MIME = {
  '.html': 'text/html; charset=utf-8',
  '.css': 'text/css; charset=utf-8',
  '.js': 'text/javascript; charset=utf-8',
  '.mjs': 'text/javascript; charset=utf-8',
  '.json': 'application/json; charset=utf-8',
  '.png': 'image/png',
  '.svg': 'image/svg+xml',
  '.ico': 'image/x-icon',
  '.txt': 'text/plain; charset=utf-8'
};

async function serveStatic(req, res, url) {
  if (url.pathname === '/favicon.ico') { res.writeHead(204); res.end(); return; }
  let rel;
  try { rel = decodeURIComponent(url.pathname); } catch (e) { rel = url.pathname; }
  rel = rel.replace(/^\/+/, '');
  if (!rel || rel === 'setup' || rel === 'setup/' || rel.endsWith('/')) rel = rel.endsWith('/') ? rel + 'index.html' : 'index.html';
  const file = path.resolve(WEB_ROOT, rel);
  if (file !== WEB_ROOT && !file.startsWith(WEB_ROOT + path.sep)) {
    res.writeHead(403, { 'Content-Type': 'text/plain' });
    res.end('Forbidden');
    return;
  }
  try {
    const body = await fs.readFile(file);
    const type = MIME[path.extname(file).toLowerCase()] || 'application/octet-stream';
    res.writeHead(200, {
      'Content-Type': type,
      'Content-Length': body.length,
      'Cache-Control': 'no-store',
      'X-Content-Type-Options': 'nosniff'
    });
    res.end(body);
  } catch (e) {
    try {
      const index = await fs.readFile(path.join(WEB_ROOT, 'index.html'));
      res.writeHead(200, {
        'Content-Type': 'text/html; charset=utf-8',
        'Content-Length': index.length,
        'Cache-Control': 'no-store'
      });
      res.end(index);
    } catch (err) {
      res.writeHead(404, { 'Content-Type': 'text/plain; charset=utf-8' });
      res.end('Not found. Run this server from the repository so firmware/web exists.');
    }
  }
}

/* ------------------------------------------------------------------ */
/* server                                                              */
/* ------------------------------------------------------------------ */
const server = http.createServer(async (req, res) => {
  const url = new URL(req.url || '/', `http://${req.headers.host || '127.0.0.1'}`);
  try {
    if (url.pathname === '/api/v1/screen') {
      if (!guard(req, res)) return;
      const frame = screenRenderer();
      res.writeHead(200, {
        'Content-Type': 'application/octet-stream',
        'Content-Length': frame.length,
        'X-Screen-Width': '240',
        'X-Screen-Height': '135',
        'X-Screen-Format': 'rgb565le',
        'Cache-Control': 'no-store'
      });
      res.end(frame);
      return;
    }
    if (url.pathname.startsWith('/api/v1/')) {
      await handleApi(req, res, url);
      return;
    }
    if (url.pathname.startsWith('/api/')) {
      return fail(res, 404, 'not_found', 'Unknown API version.');
    }
    if (req.method !== 'GET' && req.method !== 'HEAD') {
      res.writeHead(405, { 'Content-Type': 'text/plain' });
      res.end('Method not allowed');
      return;
    }
    await serveStatic(req, res, url);
  } catch (err) {
    if (!res.headersSent) {
      if (err && err.badJson) return fail(res, 400, 'bad_json', 'Body must be valid JSON.');
      console.error('mock server error:', err);
      return fail(res, 500, 'internal', 'Mock server error.');
    }
    res.end();
  }
});

server.listen(PORT, HOST, () => {
  console.log(`Kukushka web mock on http://${HOST}:${PORT}`);
  console.log(`  static: ${WEB_ROOT}`);
  console.log(`  setup needed: ${setupNeeded}  (KK_SETUP_NEEDED=1 starts fresh)`);
  console.log(`  admin password: ${adminPassword}  (KK_ADMIN_PASSWORD overrides; Basic auth, any username)`);
  console.log('  Ctrl+C to stop');
});

process.on('SIGINT', () => {
  console.log('\nStopping mock server.');
  server.close(() => process.exit(0));
  setTimeout(() => process.exit(0), 1000).unref();
});
