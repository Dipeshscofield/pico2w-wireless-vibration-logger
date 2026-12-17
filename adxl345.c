#include "adxl345.h"
#include "pico/stdlib.h"
#include "hardware/spi.h"
#include "hardware/gpio.h"
#include <stdio.h>
#include <string.h>

// SPI command bits
#define ADXL345_SPI_READ        0x80
#define ADXL345_SPI_MULTI_BYTE  0x40

bool adxl345_init(adxl345_config_t *config) {
    // Initialize SPI
    spi_init(config->spi, ADXL345_SPI_BAUDRATE);
    
    // Configure GPIO pins for SPI
    gpio_set_function(ADXL345_PIN_SCK, GPIO_FUNC_SPI);
    gpio_set_function(ADXL345_PIN_MOSI, GPIO_FUNC_SPI);
    gpio_set_function(ADXL345_PIN_MISO, GPIO_FUNC_SPI);
    
    // Configure CS pin as output
    gpio_init(config->cs_pin);
    gpio_set_dir(config->cs_pin, GPIO_OUT);
    gpio_put(config->cs_pin, 1); // CS idle high
    
    // Configure interrupt pin as input with pull-up
    if (config->int_pin != 0) {
        gpio_init(config->int_pin);
        gpio_set_dir(config->int_pin, GPIO_IN);
        gpio_pull_up(config->int_pin);
    }
    
    // Set SPI format: 8 bits, SPI mode 3 (CPOL=1, CPHA=1)
    spi_set_format(config->spi, 8, SPI_CPOL_1, SPI_CPHA_1, SPI_MSB_FIRST);
    
    // Small delay for sensor to power up
    sleep_ms(10);
    
    return true;
}

bool adxl345_verify_device_id(adxl345_config_t *config) {
    uint8_t device_id = adxl345_read_register(config, ADXL345_DEVID);
    printf("ADXL345 Device ID: 0x%02X (expected: 0x%02X)\n", device_id, ADXL345_DEVICE_ID);
    return device_id == ADXL345_DEVICE_ID;
}

bool adxl345_configure_measurement(adxl345_config_t *config, uint8_t data_rate, uint8_t range) {
    // Configure data format: full resolution + range
    uint8_t data_format = ADXL345_FULL_RES | (range & 0x03);
    if (!adxl345_write_register(config, ADXL345_DATA_FORMAT, data_format)) {
        printf("Failed to configure data format\n");
        return false;
    }
    
    // Configure bandwidth/data rate
    if (!adxl345_write_register(config, ADXL345_BW_RATE, data_rate)) {
        printf("Failed to configure data rate\n");
        return false;
    }
    
    // Enable measurement mode
    if (!adxl345_write_register(config, ADXL345_POWER_CTL, ADXL345_MEASURE_BIT)) {
        printf("Failed to enable measurement mode\n");
        return false;
    }
    
    printf("ADXL345 configured: rate=0x%02X, format=0x%02X\n", data_rate, data_format);
    return true;
}

bool adxl345_configure_fifo(adxl345_config_t *config, uint8_t mode, uint8_t watermark) {
    if (watermark > 31) {
        watermark = 31; // Maximum watermark is 31
    }
    
    uint8_t fifo_ctl = (mode << 6) | (watermark & 0x1F);
    bool success = adxl345_write_register(config, ADXL345_FIFO_CTL, fifo_ctl);
    
    if (success) {
        config->fifo_enabled = (mode != ADXL345_FIFO_BYPASS);
        config->fifo_watermark = watermark;
        printf("ADXL345 FIFO configured: mode=%d, watermark=%d\n", mode, watermark);
    } else {
        printf("Failed to configure FIFO\n");
    }
    
    return success;
}

bool adxl345_enable_interrupts(adxl345_config_t *config, uint8_t interrupt_mask) {
    // Map interrupts to INT1 pin (default)
    if (!adxl345_write_register(config, ADXL345_INT_MAP, 0x00)) {
        printf("Failed to configure interrupt mapping\n");
        return false;
    }
    
    // Enable specified interrupts
    if (!adxl345_write_register(config, ADXL345_INT_ENABLE, interrupt_mask)) {
        printf("Failed to enable interrupts\n");
        return false;
    }
    
    printf("ADXL345 interrupts enabled: 0x%02X\n", interrupt_mask);
    return true;
}

bool adxl345_read_single(adxl345_config_t *config, adxl345_data_t *data) {
    uint8_t raw_data[6];
    
    if (!adxl345_read_multiple(config, ADXL345_DATAX0, raw_data, 6)) {
        return false;
    }
    
    // Convert little-endian data to signed 16-bit values
    data->x = (int16_t)((raw_data[1] << 8) | raw_data[0]);
    data->y = (int16_t)((raw_data[3] << 8) | raw_data[2]);
    data->z = (int16_t)((raw_data[5] << 8) | raw_data[4]);
    data->timestamp_us = time_us_32();
    
    return true;
}

int adxl345_read_fifo(adxl345_config_t *config, adxl345_data_t *data_buffer, int max_samples) {
    if (!config->fifo_enabled) {
        // If FIFO is not enabled, just read one sample
        if (adxl345_read_single(config, data_buffer)) {
            return 1;
        }
        return 0;
    }
    
    uint8_t fifo_entries = adxl345_get_fifo_entries(config);
    if (fifo_entries == 0) {
        return 0;
    }
    
    int samples_to_read = (fifo_entries > max_samples) ? max_samples : fifo_entries;
    int samples_read = 0;
    
    for (int i = 0; i < samples_to_read; i++) {
        if (adxl345_read_single(config, &data_buffer[i])) {
            samples_read++;
        } else {
            break;
        }
    }
    
    return samples_read;
}

uint8_t adxl345_get_fifo_entries(adxl345_config_t *config) {
    uint8_t fifo_status = adxl345_read_register(config, ADXL345_FIFO_STATUS);
    return fifo_status & 0x3F; // Lower 6 bits contain entry count
}

bool adxl345_clear_interrupts(adxl345_config_t *config) {
    // Reading the INT_SOURCE register clears interrupts
    adxl345_read_register(config, ADXL345_INT_SOURCE);
    return true;
}

uint8_t adxl345_read_register(adxl345_config_t *config, uint8_t reg) {
    uint8_t tx_data = ADXL345_SPI_READ | reg;
    uint8_t rx_data = 0;
    
    gpio_put(config->cs_pin, 0); // Assert CS
    spi_write_read_blocking(config->spi, &tx_data, &rx_data, 1);
    spi_read_blocking(config->spi, 0x00, &rx_data, 1);
    gpio_put(config->cs_pin, 1); // Deassert CS
    
    return rx_data;
}

bool adxl345_write_register(adxl345_config_t *config, uint8_t reg, uint8_t value) {
    uint8_t tx_data[2] = {reg, value};
    
    gpio_put(config->cs_pin, 0); // Assert CS
    int bytes_written = spi_write_blocking(config->spi, tx_data, 2);
    gpio_put(config->cs_pin, 1); // Deassert CS
    
    return bytes_written == 2;
}

bool adxl345_read_multiple(adxl345_config_t *config, uint8_t reg, uint8_t *buffer, size_t len) {
    uint8_t tx_data = ADXL345_SPI_READ | ADXL345_SPI_MULTI_BYTE | reg;
    
    gpio_put(config->cs_pin, 0); // Assert CS
    spi_write_blocking(config->spi, &tx_data, 1);
    int bytes_read = spi_read_blocking(config->spi, 0x00, buffer, len);
    gpio_put(config->cs_pin, 1); // Deassert CS
    
    return bytes_read == len;
}