#ifndef NETWORK_H
#define NETWORK_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "adxl345.h"
#include "lwip/tcp.h"
#include "lwip/udp.h"
#include "lwip/ip_addr.h"

// Network configuration
#define MAX_PACKET_SIZE 1400
#define MAX_SAMPLES_PER_PACKET (MAX_PACKET_SIZE / sizeof(adxl345_data_t))
#define RECONNECT_DELAY_MS 5000
#define CONNECT_TIMEOUT_MS 10000

// Protocol types
typedef enum {
    PROTOCOL_TCP,
    PROTOCOL_UDP
} network_protocol_t;

// Network statistics
typedef struct {
    uint32_t bytes_sent;
    uint32_t packets_sent;
    uint32_t send_errors;
    uint32_t connection_failures;
    uint32_t reconnect_attempts;
    bool connected;
} network_stats_t;

// TCP connection state
typedef struct {
    struct tcp_pcb *pcb;
    ip_addr_t host_ip;
    uint16_t host_port;
    bool connected;
    bool connecting;
    uint8_t *tx_buffer;
    size_t tx_buffer_size;
    size_t tx_buffer_used;
} tcp_connection_t;

// UDP connection state
typedef struct {
    struct udp_pcb *pcb;
    ip_addr_t host_ip;
    uint16_t host_port;
    uint32_t sequence_number;
    uint8_t *tx_buffer;
    size_t tx_buffer_size;
    size_t tx_buffer_used;
} udp_connection_t;

// Network context
typedef struct {
    network_protocol_t protocol;
    network_stats_t stats;
    union {
        tcp_connection_t tcp;
        udp_connection_t udp;
    };
    bool initialized;
} network_context_t;

// Function prototypes
bool network_init(network_context_t *ctx, network_protocol_t protocol, const char *host_ip, uint16_t host_port);
bool network_connect(network_context_t *ctx);
void network_disconnect(network_context_t *ctx);
bool network_is_connected(network_context_t *ctx);
bool network_send_data(network_context_t *ctx, const adxl345_data_t *data, size_t count);
bool network_send_raw(network_context_t *ctx, const uint8_t *data, size_t len);
void network_poll(network_context_t *ctx);
network_stats_t network_get_stats(network_context_t *ctx);
void network_reset_stats(network_context_t *ctx);
void network_cleanup(network_context_t *ctx);

// Wi-Fi functions
bool wifi_init(void);
bool wifi_connect(const char *ssid, const char *password);
bool wifi_is_connected(void);
void wifi_get_ip_string(char *buffer, size_t buffer_size);

#endif // NETWORK_H