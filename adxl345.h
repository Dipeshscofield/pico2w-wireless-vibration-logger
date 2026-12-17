#ifndef ADXL345_H
#define ADXL345_H

#include <stdint.h>
#include <stdbool.h>
#include "hardware/spi.h"
#include "hardware/gpio.h"

// ADXL345 Register Addresses
#define ADXL345_DEVID           0x00
#define ADXL345_POWER_CTL       0x2D
#define ADXL345_DATA_FORMAT     0x31
#define ADXL345_BW_RATE         0x2C
#define ADXL345_FIFO_CTL        0x38
#define ADXL345_INT_ENABLE      0x2E
#define ADXL345_INT_MAP         0x2F
#define ADXL345_INT_SOURCE      0x30
#define ADXL345_FIFO_STATUS     0x39
#define ADXL345_DATAX0          0x32
#define ADXL345_DATAX1          0x33
#define ADXL345_DATAY0          0x34
#define ADXL345_DATAY1          0x35
#define ADXL345_DATAZ0          0x36
#define ADXL345_DATAZ1          0x37

// ADXL345 Values
#define ADXL345_DEVICE_ID       0xE5
#define ADXL345_MEASURE_BIT     0x08
#define ADXL345_FULL_RES        0x08
#define ADXL345_RANGE_16G       0x03

// Data rates
#define ADXL345_RATE_3200HZ     0x0F
#define ADXL345_RATE_1600HZ     0x0E
#define ADXL345_RATE_800HZ      0x0D
#define ADXL345_RATE_400HZ      0x0C

// FIFO modes
#define ADXL345_FIFO_BYPASS     0x00
#define ADXL345_FIFO_FIFO       0x01
#define ADXL345_FIFO_STREAM     0x02
#define ADXL345_FIFO_TRIGGER    0x03

// Interrupt bits
#define ADXL345_INT_WATERMARK   0x02
#define ADXL345_INT_DATA_READY  0x80

// SPI Configuration
#define ADXL345_SPI_INSTANCE    spi0
#define ADXL345_SPI_BAUDRATE    4000000  // 4 MHz
#define ADXL345_PIN_SCK         18
#define ADXL345_PIN_MOSI        19
#define ADXL345_PIN_MISO        16
#define ADXL345_PIN_CS          17
#define ADXL345_PIN_INT1        20

// Data structure for accelerometer readings
typedef struct {
    int16_t x;
    int16_t y;
    int16_t z;
    uint32_t timestamp_us;
} adxl345_data_t;

typedef struct {
    spi_inst_t *spi;
    uint cs_pin;
    uint int_pin;
    bool fifo_enabled;
    uint8_t fifo_watermark;
} adxl345_config_t;

// Function prototypes
bool adxl345_init(adxl345_config_t *config);
bool adxl345_verify_device_id(adxl345_config_t *config);
bool adxl345_configure_measurement(adxl345_config_t *config, uint8_t data_rate, uint8_t range);
bool adxl345_configure_fifo(adxl345_config_t *config, uint8_t mode, uint8_t watermark);
bool adxl345_enable_interrupts(adxl345_config_t *config, uint8_t interrupt_mask);
bool adxl345_read_single(adxl345_config_t *config, adxl345_data_t *data);
int adxl345_read_fifo(adxl345_config_t *config, adxl345_data_t *data_buffer, int max_samples);
uint8_t adxl345_get_fifo_entries(adxl345_config_t *config);
bool adxl345_clear_interrupts(adxl345_config_t *config);

// Low-level SPI functions
uint8_t adxl345_read_register(adxl345_config_t *config, uint8_t reg);
bool adxl345_write_register(adxl345_config_t *config, uint8_t reg, uint8_t value);
bool adxl345_read_multiple(adxl345_config_t *config, uint8_t reg, uint8_t *buffer, size_t len);

#endif // ADXL345_H