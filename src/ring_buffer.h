#ifndef RING_BUFFER_H
#define RING_BUFFER_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "pico/critical_section.h"
#include "adxl345.h"

// Ring buffer configuration
#define RING_BUFFER_SIZE 37000  // Number of samples (37000 * 12 bytes = 444KB)

typedef struct {
    adxl345_data_t data[RING_BUFFER_SIZE];
    volatile uint32_t head;     // Write index
    volatile uint32_t tail;     // Read index
    volatile uint32_t count;    // Number of items in buffer
    critical_section_t lock;    // Thread safety
    volatile uint32_t overruns; // Counter for buffer overruns
} ring_buffer_t;

// Function prototypes
bool ring_buffer_init(ring_buffer_t *rb);
bool ring_buffer_put(ring_buffer_t *rb, const adxl345_data_t *item);
bool ring_buffer_get(ring_buffer_t *rb, adxl345_data_t *item);
bool ring_buffer_put_multiple(ring_buffer_t *rb, const adxl345_data_t *items, size_t count, size_t *items_written);
bool ring_buffer_get_multiple(ring_buffer_t *rb, adxl345_data_t *items, size_t max_count, size_t *items_read);
uint32_t ring_buffer_count(ring_buffer_t *rb);
uint32_t ring_buffer_space_available(ring_buffer_t *rb);
bool ring_buffer_is_full(ring_buffer_t *rb);
bool ring_buffer_is_empty(ring_buffer_t *rb);
void ring_buffer_clear(ring_buffer_t *rb);
uint32_t ring_buffer_get_overruns(ring_buffer_t *rb);

#endif // RING_BUFFER_H