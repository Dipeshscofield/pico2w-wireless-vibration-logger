#include "ring_buffer.h"
#include "pico/stdlib.h"
#include <string.h>

bool ring_buffer_init(ring_buffer_t *rb) {
    if (!rb) return false;
    
    rb->head = 0;
    rb->tail = 0;
    rb->count = 0;
    rb->overruns = 0;
    
    critical_section_init(&rb->lock);
    
    return true;
}

bool ring_buffer_put(ring_buffer_t *rb, const adxl345_data_t *item) {
    if (!rb || !item) return false;
    
    critical_section_enter_blocking(&rb->lock);
    
    if (rb->count >= RING_BUFFER_SIZE) {
        // Buffer full - increment overrun counter and overwrite oldest
        rb->overruns++;
        rb->tail = (rb->tail + 1) % RING_BUFFER_SIZE;
    } else {
        rb->count++;
    }
    
    rb->data[rb->head] = *item;
    rb->head = (rb->head + 1) % RING_BUFFER_SIZE;
    
    critical_section_exit(&rb->lock);
    
    return true;
}

bool ring_buffer_get(ring_buffer_t *rb, adxl345_data_t *item) {
    if (!rb || !item) return false;
    
    critical_section_enter_blocking(&rb->lock);
    
    if (rb->count == 0) {
        critical_section_exit(&rb->lock);
        return false;
    }
    
    *item = rb->data[rb->tail];
    rb->tail = (rb->tail + 1) % RING_BUFFER_SIZE;
    rb->count--;
    
    critical_section_exit(&rb->lock);
    
    return true;
}

bool ring_buffer_put_multiple(ring_buffer_t *rb, const adxl345_data_t *items, size_t count, size_t *items_written) {
    if (!rb || !items || count == 0) {
        if (items_written) *items_written = 0;
        return false;
    }
    
    critical_section_enter_blocking(&rb->lock);
    
    size_t written = 0;
    for (size_t i = 0; i < count; i++) {
        if (rb->count >= RING_BUFFER_SIZE) {
            // Buffer full - increment overrun counter and overwrite oldest
            rb->overruns++;
            rb->tail = (rb->tail + 1) % RING_BUFFER_SIZE;
        } else {
            rb->count++;
        }
        
        rb->data[rb->head] = items[i];
        rb->head = (rb->head + 1) % RING_BUFFER_SIZE;
        written++;
    }
    
    if (items_written) *items_written = written;
    
    critical_section_exit(&rb->lock);
    
    return written == count;
}

bool ring_buffer_get_multiple(ring_buffer_t *rb, adxl345_data_t *items, size_t max_count, size_t *items_read) {
    if (!rb || !items || max_count == 0) {
        if (items_read) *items_read = 0;
        return false;
    }
    
    critical_section_enter_blocking(&rb->lock);
    
    size_t available = rb->count;
    size_t to_read = (available > max_count) ? max_count : available;
    size_t read = 0;
    
    for (size_t i = 0; i < to_read; i++) {
        items[i] = rb->data[rb->tail];
        rb->tail = (rb->tail + 1) % RING_BUFFER_SIZE;
        rb->count--;
        read++;
    }
    
    if (items_read) *items_read = read;
    
    critical_section_exit(&rb->lock);
    
    return read > 0;
}

uint32_t ring_buffer_count(ring_buffer_t *rb) {
    if (!rb) return 0;
    
    critical_section_enter_blocking(&rb->lock);
    uint32_t count = rb->count;
    critical_section_exit(&rb->lock);
    
    return count;
}

uint32_t ring_buffer_space_available(ring_buffer_t *rb) {
    if (!rb) return 0;
    
    critical_section_enter_blocking(&rb->lock);
    uint32_t space = RING_BUFFER_SIZE - rb->count;
    critical_section_exit(&rb->lock);
    
    return space;
}

bool ring_buffer_is_full(ring_buffer_t *rb) {
    return ring_buffer_count(rb) >= RING_BUFFER_SIZE;
}

bool ring_buffer_is_empty(ring_buffer_t *rb) {
    return ring_buffer_count(rb) == 0;
}

void ring_buffer_clear(ring_buffer_t *rb) {
    if (!rb) return;
    
    critical_section_enter_blocking(&rb->lock);
    rb->head = 0;
    rb->tail = 0;
    rb->count = 0;
    critical_section_exit(&rb->lock);
}

uint32_t ring_buffer_get_overruns(ring_buffer_t *rb) {
    if (!rb) return 0;
    
    critical_section_enter_blocking(&rb->lock);
    uint32_t overruns = rb->overruns;
    critical_section_exit(&rb->lock);
    
    return overruns;
}