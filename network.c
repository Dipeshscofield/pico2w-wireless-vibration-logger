#include "network.h"
#include "pico/stdlib.h"
#include "pico/cyw43_arch.h"
#include "lwip/tcp.h"
#include "lwip/udp.h"
#include "lwip/pbuf.h"
#include "lwip/err.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

// Static buffer for network transmission
static uint8_t g_tx_buffer[MAX_PACKET_SIZE];

// TCP callback functions
static err_t tcp_connected_callback(void *arg, struct tcp_pcb *pcb, err_t err);
static err_t tcp_recv_callback(void *arg, struct tcp_pcb *pcb, struct pbuf *p, err_t err);
static err_t tcp_sent_callback(void *arg, struct tcp_pcb *pcb, u16_t len);
static void tcp_error_callback(void *arg, err_t err);

bool network_init(network_context_t *ctx, network_protocol_t protocol, const char *host_ip, uint16_t host_port) {
    if (!ctx || !host_ip) return false;
    
    memset(ctx, 0, sizeof(network_context_t));
    ctx->protocol = protocol;
    ctx->initialized = true;
    
    // Parse IP address
    if (!ip4addr_aton(host_ip, (ip4_addr_t*)&ctx->tcp.host_ip)) {
        printf("Failed to parse host IP: %s\n", host_ip);
        return false;
    }
    
    if (protocol == PROTOCOL_TCP) {
        ctx->tcp.host_port = host_port;
        ctx->tcp.tx_buffer = g_tx_buffer;
        ctx->tcp.tx_buffer_size = MAX_PACKET_SIZE;
    } else {
        ctx->udp.host_port = host_port;
        ctx->udp.tx_buffer = g_tx_buffer;
        ctx->udp.tx_buffer_size = MAX_PACKET_SIZE;
        ctx->udp.sequence_number = 0;
    }
    
    printf("Network initialized: %s %s:%d\n", 
           protocol == PROTOCOL_TCP ? "TCP" : "UDP", host_ip, host_port);
    return true;
}

bool network_connect(network_context_t *ctx) {
    if (!ctx || !ctx->initialized) return false;
    
    if (ctx->protocol == PROTOCOL_TCP) {
        if (ctx->tcp.connected || ctx->tcp.connecting) {
            return ctx->tcp.connected;
        }
        
        ctx->tcp.pcb = tcp_new();
        if (!ctx->tcp.pcb) {
            printf("Failed to create TCP PCB\n");
            ctx->stats.connection_failures++;
            return false;
        }
        
        tcp_arg(ctx->tcp.pcb, ctx);
        tcp_recv(ctx->tcp.pcb, tcp_recv_callback);
        tcp_sent(ctx->tcp.pcb, tcp_sent_callback);
        tcp_err(ctx->tcp.pcb, tcp_error_callback);
        
        ctx->tcp.connecting = true;
        err_t err = tcp_connect(ctx->tcp.pcb, &ctx->tcp.host_ip, ctx->tcp.host_port, tcp_connected_callback);
        
        if (err != ERR_OK) {
            printf("TCP connect failed: %d\n", err);
            tcp_close(ctx->tcp.pcb);
            ctx->tcp.pcb = NULL;
            ctx->tcp.connecting = false;
            ctx->stats.connection_failures++;
            return false;
        }
        
        printf("TCP connecting...\n");
        return true;
        
    } else { // UDP
        ctx->udp.pcb = udp_new();
        if (!ctx->udp.pcb) {
            printf("Failed to create UDP PCB\n");
            ctx->stats.connection_failures++;
            return false;
        }
        
        printf("UDP ready\n");
        return true;
    }
}

void network_disconnect(network_context_t *ctx) {
    if (!ctx) return;
    
    if (ctx->protocol == PROTOCOL_TCP && ctx->tcp.pcb) {
        tcp_close(ctx->tcp.pcb);
        ctx->tcp.pcb = NULL;
        ctx->tcp.connected = false;
        ctx->tcp.connecting = false;
    } else if (ctx->protocol == PROTOCOL_UDP && ctx->udp.pcb) {
        udp_remove(ctx->udp.pcb);
        ctx->udp.pcb = NULL;
    }
    
    printf("Network disconnected\n");
}

bool network_is_connected(network_context_t *ctx) {
    if (!ctx) return false;
    
    if (ctx->protocol == PROTOCOL_TCP) {
        return ctx->tcp.connected;
    } else {
        return ctx->udp.pcb != NULL;
    }
}

bool network_send_data(network_context_t *ctx, const adxl345_data_t *data, size_t count) {
    if (!ctx || !data || count == 0 || !network_is_connected(ctx)) {
        return false;
    }
    
    // For UDP, add sequence number to each packet
    if (ctx->protocol == PROTOCOL_UDP) {
        // Create packet with sequence number + data
        size_t packet_size = sizeof(uint32_t) + (count * sizeof(adxl345_data_t));
        
        if (packet_size > ctx->udp.tx_buffer_size) {
            printf("Packet too large: %zu bytes\n", packet_size);
            return false;
        }
        
        // Copy sequence number
        memcpy(ctx->udp.tx_buffer, &ctx->udp.sequence_number, sizeof(uint32_t));
        // Copy data
        memcpy(ctx->udp.tx_buffer + sizeof(uint32_t), data, count * sizeof(adxl345_data_t));
        
        ctx->udp.sequence_number++;
        
        return network_send_raw(ctx, ctx->udp.tx_buffer, packet_size);
    } else {
        // TCP - send raw data
        return network_send_raw(ctx, (const uint8_t*)data, count * sizeof(adxl345_data_t));
    }
}

bool network_send_raw(network_context_t *ctx, const uint8_t *data, size_t len) {
    if (!ctx || !data || len == 0 || !network_is_connected(ctx)) {
        return false;
    }
    
    if (ctx->protocol == PROTOCOL_TCP) {
        err_t err = tcp_write(ctx->tcp.pcb, data, len, TCP_WRITE_FLAG_COPY);
        if (err != ERR_OK) {
            printf("TCP write failed: %d\n", err);
            ctx->stats.send_errors++;
            return false;
        }
        
        err = tcp_output(ctx->tcp.pcb);
        if (err != ERR_OK) {
            printf("TCP output failed: %d\n", err);
            ctx->stats.send_errors++;
            return false;
        }
        
    } else { // UDP
        struct pbuf *p = pbuf_alloc(PBUF_TRANSPORT, len, PBUF_RAM);
        if (!p) {
            printf("Failed to allocate pbuf\n");
            ctx->stats.send_errors++;
            return false;
        }
        
        memcpy(p->payload, data, len);
        
        err_t err = udp_sendto(ctx->udp.pcb, p, &ctx->udp.host_ip, ctx->udp.host_port);
        pbuf_free(p);
        
        if (err != ERR_OK) {
            printf("UDP send failed: %d\n", err);
            ctx->stats.send_errors++;
            return false;
        }
    }
    
    ctx->stats.bytes_sent += len;
    ctx->stats.packets_sent++;
    return true;
}

void network_poll(network_context_t *ctx) {
    // This is handled by the background thread in threadsafe_background mode
    cyw43_arch_poll();
}

network_stats_t network_get_stats(network_context_t *ctx) {
    if (!ctx) {
        network_stats_t empty = {0};
        return empty;
    }
    
    ctx->stats.connected = network_is_connected(ctx);
    return ctx->stats;
}

void network_reset_stats(network_context_t *ctx) {
    if (!ctx) return;
    
    bool was_connected = ctx->stats.connected;
    memset(&ctx->stats, 0, sizeof(network_stats_t));
    ctx->stats.connected = was_connected;
}

void network_cleanup(network_context_t *ctx) {
    if (!ctx) return;
    
    network_disconnect(ctx);
    ctx->initialized = false;
}

// Wi-Fi functions
bool wifi_init(void) {
    if (cyw43_arch_init()) {
        printf("Failed to initialize cyw43\n");
        return false;
    }
    
    cyw43_arch_enable_sta_mode();
    printf("Wi-Fi initialized\n");
    return true;
}

bool wifi_connect(const char *ssid, const char *password) {
    if (!ssid || !password) return false;
    
    printf("Connecting to Wi-Fi: %s\n", ssid);
    
    if (cyw43_arch_wifi_connect_timeout_ms(ssid, password, CYW43_AUTH_WPA2_AES_PSK, CONNECT_TIMEOUT_MS)) {
        printf("Failed to connect to Wi-Fi\n");
        return false;
    }
    
    printf("Wi-Fi connected successfully\n");
    
    char ip_str[16];
    wifi_get_ip_string(ip_str, sizeof(ip_str));
    printf("IP Address: %s\n", ip_str);
    
    return true;
}

bool wifi_is_connected(void) {
    return cyw43_tcpip_link_status(&cyw43_state, CYW43_ITF_STA) == CYW43_LINK_UP;
}

void wifi_get_ip_string(char *buffer, size_t buffer_size) {
    if (!buffer || buffer_size < 16) return;
    
    uint32_t ip = cyw43_state.netif[CYW43_ITF_STA].ip_addr.addr;
    snprintf(buffer, buffer_size, "%d.%d.%d.%d",
             ip & 0xFF, (ip >> 8) & 0xFF, (ip >> 16) & 0xFF, (ip >> 24) & 0xFF);
}

// TCP callback implementations
static err_t tcp_connected_callback(void *arg, struct tcp_pcb *pcb, err_t err) {
    network_context_t *ctx = (network_context_t*)arg;
    
    if (err != ERR_OK || !ctx) {
        printf("TCP connection failed: %d\n", err);
        if (ctx) {
            ctx->stats.connection_failures++;
            ctx->tcp.connecting = false;
        }
        return err;
    }
    
    ctx->tcp.connected = true;
    ctx->tcp.connecting = false;
    printf("TCP connected\n");
    
    return ERR_OK;
}

static err_t tcp_recv_callback(void *arg, struct tcp_pcb *pcb, struct pbuf *p, err_t err) {
    // We don't expect to receive data, but need to handle it
    if (p) {
        tcp_recved(pcb, p->tot_len);
        pbuf_free(p);
    }
    return ERR_OK;
}

static err_t tcp_sent_callback(void *arg, struct tcp_pcb *pcb, u16_t len) {
    // Data was sent successfully - could update statistics here
    return ERR_OK;
}

static void tcp_error_callback(void *arg, err_t err) {
    network_context_t *ctx = (network_context_t*)arg;
    
    printf("TCP error: %d\n", err);
    
    if (ctx) {
        ctx->tcp.connected = false;
        ctx->tcp.connecting = false;
        ctx->tcp.pcb = NULL;  // PCB is freed by lwIP
        ctx->stats.send_errors++;
    }
}