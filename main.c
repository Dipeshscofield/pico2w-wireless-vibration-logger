#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "pico/stdlib.h"
#include "pico/multicore.h"
#include "pico/cyw43_arch.h"
#include "hardware/gpio.h"
#include "hardware/irq.h"
#include "hardware/timer.h"
#include "adxl345.h"
#include "network.h"
#include "ring_buffer.h"

// Configuration
#define LED_PIN PICO_DEFAULT_LED_PIN
#define SAMPLE_RATE_HZ 3200
#define FIFO_WATERMARK 28
#define BATCH_SIZE 32
#define STATUS_PRINT_INTERVAL_MS 5000

// Global variables
static adxl345_config_t g_sensor_config;
static ring_buffer_t g_ring_buffer;
static network_context_t g_network_ctx;
static volatile bool g_running = true;
static volatile uint32_t g_samples_collected = 0;
static volatile uint32_t g_interrupt_count = 0;

// Forward declarations
void core1_main(void);
void sensor_interrupt_handler(uint gpio, uint32_t events);
void print_status(void);
bool initialize_system(void);
void cleanup_system(void);

int main() {
    stdio_init_all();
    
    // Wait a moment for USB serial to be ready
    sleep_ms(2000);
    
    printf("\n=== Wireless Vibration Data Logger ===\n");
    printf("Initializing system...\n");
    
    if (!initialize_system()) {
        printf("System initialization failed!\n");
        return -1;
    }
    
    printf("Starting dual-core operation...\n");
    printf("Core 0: Network transmission\n");
    printf("Core 1: Sensor data collection\n");
    
    // Launch sensor collection on core 1
    multicore_launch_core1(core1_main);
    
    // Core 0: Network transmission loop
    uint32_t last_status_time = 0;
    adxl345_data_t batch_buffer[BATCH_SIZE];
    
    while (g_running) {
        // Check if we have data to send
        size_t samples_available = ring_buffer_count(&g_ring_buffer);
        
        if (samples_available >= BATCH_SIZE) {
            // Read a batch of samples
            size_t samples_read = 0;
            if (ring_buffer_get_multiple(&g_ring_buffer, batch_buffer, BATCH_SIZE, &samples_read)) {
                // Send data over network
                if (network_is_connected(&g_network_ctx)) {
                    if (!network_send_data(&g_network_ctx, batch_buffer, samples_read)) {
                        // Send failed - try to reconnect
                        printf("Send failed, attempting reconnection...\n");
                        network_disconnect(&g_network_ctx);
                        sleep_ms(1000);
                        network_connect(&g_network_ctx);
                    }
                } else {
                    // Not connected - try to connect
                    printf("Not connected, attempting connection...\n");
                    network_connect(&g_network_ctx);
                }
            }
        } else if (samples_available > 0) {
            // Send smaller batch if we have some data but less than full batch
            size_t samples_read = 0;
            if (ring_buffer_get_multiple(&g_ring_buffer, batch_buffer, samples_available, &samples_read)) {
                if (network_is_connected(&g_network_ctx)) {
                    network_send_data(&g_network_ctx, batch_buffer, samples_read);
                }
            }
        }
        
        // Network polling
        network_poll(&g_network_ctx);
        
        // Print status periodically
        uint32_t now = time_us_32() / 1000;
        if (now - last_status_time >= STATUS_PRINT_INTERVAL_MS) {
            print_status();
            last_status_time = now;
        }
        
        // Toggle LED to show activity
        cyw43_arch_gpio_put(CYW43_WL_GPIO_LED_PIN, (now / 500) % 2);
        
        // Small delay to prevent busy waiting
        sleep_ms(100);
    }
    
    printf("Shutting down...\n");
    cleanup_system();
    
    return 0;
}

void core1_main(void) {
    printf("Core 1: Sensor collection started\n");
    
    adxl345_data_t fifo_buffer[32];  // FIFO can hold up to 32 samples
    uint32_t last_read_time = 0;
    
    while (g_running) {
        // Check if interrupt occurred or if it's time for a poll
        uint32_t now = time_us_32();
        bool should_read = false;
        
        // Check interrupt pin
        if (g_sensor_config.int_pin && !gpio_get(g_sensor_config.int_pin)) {
            should_read = true;
        }
        
        // Also poll periodically in case interrupts are missed
        if (now - last_read_time >= (1000000 / SAMPLE_RATE_HZ)) {
            should_read = true;
            last_read_time = now;
        }
        
        if (should_read) {
            // Clear interrupts
            adxl345_clear_interrupts(&g_sensor_config);
            
            // Read samples from FIFO
            int samples_read = adxl345_read_fifo(&g_sensor_config, fifo_buffer, 32);
            
            if (samples_read > 0) {
                // Add samples to ring buffer
                size_t samples_written = 0;
                ring_buffer_put_multiple(&g_ring_buffer, fifo_buffer, samples_read, &samples_written);
                
                g_samples_collected += samples_written;
                
                if (samples_written < samples_read) {
                    printf("Warning: Ring buffer full, lost %d samples\n", 
                           (int)(samples_read - samples_written));
                }
            }
        }
        
        // Small delay to prevent busy waiting
        sleep_us(25);
    }
    
    printf("Core 1: Sensor collection stopped\n");
}

void sensor_interrupt_handler(uint gpio, uint32_t events) {
    g_interrupt_count++;
    // Actual processing is done in the main loop to avoid long ISR
}

void print_status(void) {
    network_stats_t stats = network_get_stats(&g_network_ctx);
    uint32_t ring_count = ring_buffer_count(&g_ring_buffer);
    uint32_t overruns = ring_buffer_get_overruns(&g_ring_buffer);
    
    printf("Status: Samples=%lu, RingBuf=%lu, Overruns=%lu, IntCount=%lu\n",
           g_samples_collected, ring_count, overruns, g_interrupt_count);
    
    printf("Network: Connected=%s, BytesSent=%lu, PacketsSent=%lu, Errors=%lu\n",
           stats.connected ? "YES" : "NO", stats.bytes_sent, stats.packets_sent, stats.send_errors);
    
    if (overruns > 0) {
        printf("WARNING: Buffer overruns detected! Network may be too slow.\n");
    }
}

bool initialize_system(void) {
    // Initialize ring buffer
    if (!ring_buffer_init(&g_ring_buffer)) {
        printf("Failed to initialize ring buffer\n");
        return false;
    }
    
    // Initialize Wi-Fi
    if (!wifi_init()) {
        printf("Failed to initialize Wi-Fi\n");
        return false;
    }
    
    // Connect to Wi-Fi
    #ifdef WIFI_SSID
    if (!wifi_connect(WIFI_SSID, WIFI_PASSWORD)) {
        printf("Failed to connect to Wi-Fi\n");
        return false;
    }
    #else
    printf("ERROR: WIFI_SSID not defined. Pass -DWIFI_SSID and -DWIFI_PASSWORD to cmake\n");
    return false;
    #endif
    
    // Initialize network
    #ifdef HOST_IP
    if (!network_init(&g_network_ctx, PROTOCOL_TCP, HOST_IP, HOST_PORT)) {
        printf("Failed to initialize network\n");
        return false;
    }
    #else
    printf("ERROR: HOST_IP not defined. Pass -DHOST_IP to cmake\n");
    return false;
    #endif
    
    // Connect to host
    if (!network_connect(&g_network_ctx)) {
        printf("Failed to connect to host (will retry during operation)\n");
        // Don't return false here - we'll retry during operation
    }
    
    // Initialize sensor configuration
    g_sensor_config.spi = ADXL345_SPI_INSTANCE;
    g_sensor_config.cs_pin = ADXL345_PIN_CS;
    g_sensor_config.int_pin = ADXL345_PIN_INT1;
    g_sensor_config.fifo_enabled = false;  // Will be set by configure_fifo
    
    // Initialize ADXL345
    if (!adxl345_init(&g_sensor_config)) {
        printf("Failed to initialize ADXL345 SPI\n");
        return false;
    }
    
    // Verify device ID
    if (!adxl345_verify_device_id(&g_sensor_config)) {
        printf("ADXL345 device ID verification failed\n");
        return false;
    }
    
    // Configure measurement parameters
    if (!adxl345_configure_measurement(&g_sensor_config, ADXL345_RATE_3200HZ, ADXL345_RANGE_16G)) {
        printf("Failed to configure ADXL345 measurement\n");
        return false;
    }
    
    // Configure FIFO
    if (!adxl345_configure_fifo(&g_sensor_config, ADXL345_FIFO_STREAM, FIFO_WATERMARK)) {
        printf("Failed to configure ADXL345 FIFO\n");
        return false;
    }
    
    // Enable interrupts
    if (!adxl345_enable_interrupts(&g_sensor_config, ADXL345_INT_WATERMARK)) {
        printf("Failed to enable ADXL345 interrupts\n");
        return false;
    }
    
    // Set up GPIO interrupt for sensor
    gpio_set_irq_enabled_with_callback(g_sensor_config.int_pin, GPIO_IRQ_EDGE_FALL, 
                                       true, &sensor_interrupt_handler);
    
    printf("System initialization complete\n");
    printf("Sensor: ADXL345 @ %d Hz, ±16g range\n", SAMPLE_RATE_HZ);
    printf("FIFO: Stream mode, watermark=%d\n", FIFO_WATERMARK);
    printf("Network: %s %s:%d\n", 
           g_network_ctx.protocol == PROTOCOL_TCP ? "TCP" : "UDP",
           HOST_IP, HOST_PORT);
    
    return true;
}

void cleanup_system(void) {
    g_running = false;
    
    // Wait for core 1 to finish
    multicore_reset_core1();
    
    // Disable sensor interrupt
    gpio_set_irq_enabled(g_sensor_config.int_pin, GPIO_IRQ_EDGE_FALL, false);
    
    // Cleanup network
    network_cleanup(&g_network_ctx);
    
    // Cleanup Wi-Fi
    cyw43_arch_deinit();
    
    printf("System cleanup complete\n");
}