/* Kukushka 2.0 - Wi-Fi (AP + STA), mDNS, captive DNS
 *
 * Recovery contract: kk_net keeps itself alive. When the station drops, the
 * setup AP is re-enabled (unless ap_always turns it off while connected) and
 * the reconnect retries 5 s, 10 s, 20 s, then every 30 s, reset on success. A
 * periodic watchdog re-asserts WIFI_MODE_APSTA if the AP interface is down, so
 * the clock can always be configured again without a reboot. Runtime Wi-Fi
 * errors are logged, never asserted: kk_net_init() returning an error only
 * degrades networking, the clock keeps running.
 */
#ifndef KK_NET_H
#define KK_NET_H

#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    KK_WIFI_AP = 0,
    KK_WIFI_CONNECTING,
    KK_WIFI_CONNECTED,
    KK_WIFI_OFFLINE,
} kk_wifi_state_t;

typedef struct {
    char ssid[33];
    int8_t rssi;
    bool auth;
    uint8_t channel;
} kk_wifi_ap_t;

typedef struct {
    kk_wifi_state_t state;
    char ssid[33];
    char ip[16];
    int8_t rssi;
    char ap_ssid[33];
    char ap_ip[16];
    uint8_t ap_clients;
    char last_error[64];
    bool join_pending;
    char join_error[64];
} kk_net_status_t;

esp_err_t kk_net_init(void);

void kk_net_status(kk_net_status_t *out);
const char *kk_net_state_name(kk_wifi_state_t state);

/* Blocks up to `timeout_ms` while scanning; returns count (<= max). */
int kk_net_scan(kk_wifi_ap_t *out, int max, int timeout_ms);

/* Async connect: state moves to kk_net_connecting; poll kk_net_status(). */
esp_err_t kk_net_connect(const char *ssid, const char *password, bool finish_setup);
esp_err_t kk_net_disconnect(void);

/* Waits for the given state; returns true when reached. */
bool kk_net_wait(kk_wifi_state_t state, int timeout_ms);

const char *kk_net_ap_ssid(void);
const char *kk_net_ap_ip(void);

#ifdef __cplusplus
}
#endif

#endif /* KK_NET_H */
