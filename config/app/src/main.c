/* Based on Zephyr samples/hello_world and samples/net/wifi/apsta_mode.
 * Copyright (c) 2012-2014 Wind River Systems, Inc.
 * Copyright (c) 2024 Muhammad Haziq
 * SPDX-License-Identifier: Apache-2.0
 */
#include <stdio.h>
#include <string.h>
#include <zephyr/kernel.h>
#include <zephyr/random/random.h>
#include <zephyr/net/net_if.h>
#include <zephyr/net/net_ip.h>
#include <zephyr/net/net_mgmt.h>
#include <zephyr/net/wifi_mgmt.h>
#include <zephyr/net/dhcpv4_server.h>
#include <zephyr/net/socket.h>

#define MAX_APS 24
struct entry { char ssid[33]; int rssi; unsigned int channel; };
static struct entry aps[MAX_APS];
static int ap_count;
static struct k_mutex lock;
static struct net_if *ap_iface, *sta_iface;
static struct net_mgmt_event_callback cb;
static char psk[17];
static const char ssid[] = "SuperMini-Monitor";

static void wifi_event(struct net_mgmt_event_callback *callback, uint64_t event,
                       struct net_if *iface)
{
    ARG_UNUSED(iface);
    if (event == NET_EVENT_WIFI_SCAN_RESULT && callback->info) {
        const struct wifi_scan_result *r = callback->info;
        k_mutex_lock(&lock, K_FOREVER);
        if (ap_count < MAX_APS) {
            struct entry *e = &aps[ap_count++];
            size_t n = MIN((size_t)r->ssid_length, sizeof(e->ssid) - 1);
            for (size_t i = 0; i < n; i++) {
                unsigned char c = r->ssid[i];
                e->ssid[i] = (c >= 32 && c < 127 && c != '<' && c != '>' && c != '&') ? c : '?';
            }
            e->ssid[n] = 0; e->rssi = r->rssi; e->channel = r->channel;
        }
        k_mutex_unlock(&lock);
    }
}

static int start_ap(void)
{
    struct net_in_addr addr, mask, pool;
    struct wifi_connect_req_params cfg = {0};
    if (!ap_iface || !sta_iface) return -1;
    net_addr_pton(NET_AF_INET, "192.168.4.1", &addr);
    net_addr_pton(NET_AF_INET, "255.255.255.0", &mask);
    net_addr_pton(NET_AF_INET, "192.168.4.10", &pool);
    if (!net_if_ipv4_addr_add(ap_iface, &addr, NET_ADDR_MANUAL, 0)) return -2;
    if (!net_if_ipv4_set_netmask_by_addr(ap_iface, &addr, &mask)) return -3;
    net_if_ipv4_set_gw(ap_iface, &addr);
    if (net_dhcpv4_server_start(ap_iface, &pool)) return -4;
    uint8_t random_bytes[8];
    if (sys_csrand_get(random_bytes, sizeof(random_bytes)) != 0) return -5;
    for (size_t i = 0; i < sizeof(random_bytes); i++) {
        snprintf(psk + 2 * i, sizeof(psk) - 2 * i, "%02x", random_bytes[i]);
    }
    cfg.ssid = (const uint8_t *)ssid; cfg.ssid_length = strlen(ssid);
    cfg.psk = (const uint8_t *)psk; cfg.psk_length = strlen(psk);
    cfg.channel = WIFI_CHANNEL_ANY; cfg.band = WIFI_FREQ_BAND_2_4_GHZ;
    cfg.security = WIFI_SECURITY_TYPE_PSK;
    int ret = net_mgmt(NET_REQUEST_WIFI_AP_ENABLE, ap_iface, &cfg, sizeof(cfg));
    if (!ret) printf("Monitor AP: %s; password: %s; http://192.168.4.1/\n", ssid, psk);
    return ret;
}

static void scan(void)
{
    k_mutex_lock(&lock, K_FOREVER); ap_count = 0; k_mutex_unlock(&lock);
    int r = net_mgmt(NET_REQUEST_WIFI_SCAN, sta_iface, NULL, 0);
    if (r) printf("Wi-Fi scan request failed: %d\n", r);
}

int main(void)
{
    printf("Hello World! %s\n", CONFIG_BOARD_TARGET);
    k_mutex_init(&lock);
    net_mgmt_init_event_callback(&cb, wifi_event, NET_EVENT_WIFI_SCAN_RESULT);
    net_mgmt_add_event_callback(&cb);
    ap_iface = net_if_get_wifi_sap(); sta_iface = net_if_get_wifi_sta();
    int err = start_ap();
    if (err) { printf("AP setup failed: %d\n", err); return err; }
    int server = zsock_socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (server < 0) return -1;
    struct sockaddr_in local = { .sin_family = AF_INET, .sin_port = htons(80),
                                 .sin_addr = { .s_addr = htonl(INADDR_ANY) } };
    if (zsock_bind(server, (struct sockaddr *)&local, sizeof(local)) || zsock_listen(server, 2)) return -1;
    scan();
    for (;;) {
        int client = zsock_accept(server, NULL, NULL);
        if (client < 0) continue;
        char req[256]; int n = zsock_recv(client, req, sizeof(req)-1, 0);
        if (n > 0) {
            req[n] = 0;
            const char head[] = "HTTP/1.0 200 OK\r\nContent-Type: text/html; charset=utf-8\r\nCache-Control: no-store\r\n\r\n<!doctype html><meta name=viewport content='width=device-width'><title>SuperMini monitor</title><h1>Wi-Fi monitor</h1><p>Passive discovery; results may be incomplete.</p><p><a href='/scan'>Refresh scan</a></p><table><tr><th>SSID</th><th>Channel</th><th>RSSI dBm</th></tr>";
            if (!strncmp(req, "GET /scan ", 10)) scan();
            zsock_send(client, head, sizeof(head)-1, 0);
            k_mutex_lock(&lock, K_FOREVER);
            for (int i=0; i<ap_count; i++) {
                char row[160]; int len = snprintf(row, sizeof(row), "<tr><td>%s</td><td>%u</td><td>%d</td></tr>", aps[i].ssid, aps[i].channel, aps[i].rssi);
                if (len > 0 && len < sizeof(row)) zsock_send(client, row, len, 0);
            }
            k_mutex_unlock(&lock);
            zsock_send(client, "</table>", 8, 0);
        }
        zsock_close(client);
    }
    return 0;
}
