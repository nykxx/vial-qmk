// SPDX-License-Identifier: GPL-2.0-or-later
// PAW3395 custom pointing device for Realball (RP2040-Tiny).
// Initialization/register timings adapted from nazo6/rktk (MIT); see paw3395_init.h.
// The sensor driver and initialization tables stay inside the realball directory.
#include "pointing_device.h"
#include "spi_master.h"
#include "wait.h"
#include "debug.h"
#include "paw3395_init.h"

enum {
    REG_PRODUCT_ID     = 0x00,
    REG_MOTION         = 0x02,
    REG_DELTA_Y_H      = 0x06,
    REG_MOTION_BURST   = 0x16,
    REG_POWER_UP_RESET = 0x3A,
    REG_SET_RESOLUTION = 0x47,
    REG_RESOLUTION_X_L = 0x48,
    REG_RESOLUTION_X_H = 0x49,
    REG_RESOLUTION_Y_L = 0x4A,
    REG_RESOLUTION_Y_H = 0x4B,
    REG_INV_PRODUCT_ID = 0x5F,
    REG_INIT_STATUS    = 0x6C,
};

static bool     sensor_ready;
static uint16_t current_cpi;

static bool select_sensor(void) {
    if (!spi_start(PAW3395_CS_PIN, false, 3, PAW3395_SPI_DIVISOR)) {
        spi_stop(); // Release the ChibiOS bus lock even when spi_start fails.
        return false;
    }
    wait_us(1); // NCS -> SCLK: >= 120 ns
    return true;
}

static bool write_reg(uint8_t reg, uint8_t value) {
    if (!select_sensor()) return false;
    uint8_t data[] = {reg | 0x80, value};
    bool    ok     = spi_transmit(data, sizeof(data)) == SPI_STATUS_SUCCESS;
    wait_us(1); // Last SCLK -> NCS: >= 1 us (write)
    spi_stop();
    wait_us(5); // Register write -> next read/write
    return ok;
}

static bool read_data(uint8_t reg, uint8_t *data, uint16_t length) {
    if (!select_sensor()) return false;
    bool ok = spi_write(reg & 0x7F) >= 0;
    wait_us(2); // Address -> data (tSRAD)
    if (ok) ok = spi_receive(data, length) == SPI_STATUS_SUCCESS;
    wait_us(1); // Last SCLK -> NCS: >= 120 ns (read)
    spi_stop();
    wait_us(2); // Read -> next command; also covers burst exit >= 500 ns
    return ok;
}

static bool write_sequence(const uint8_t (*sequence)[2], size_t count) {
    for (size_t i = 0; i < count; ++i) {
        if (!write_reg(sequence[i][0], sequence[i][1])) return false;
    }
    return true;
}
#define WRITE_SEQUENCE(sequence) write_sequence(sequence, sizeof(sequence) / sizeof(sequence[0]))

static bool configure_cpi(uint16_t cpi) {
    // PAW3395 hardware supports 50..26000 CPI in steps of 50.
    // The shared Realball adjustment UI uses 200..3200, in steps of 200.
    if (cpi < 50) cpi = 50;
    if (cpi > 26000) cpi = 26000;
    uint16_t resolution = cpi / 50 - 1;
    if (!write_reg(REG_RESOLUTION_X_L, resolution & 0xFF) ||
        !write_reg(REG_RESOLUTION_X_H, resolution >> 8) ||
        !write_reg(REG_RESOLUTION_Y_L, resolution & 0xFF) ||
        !write_reg(REG_RESOLUTION_Y_H, resolution >> 8) ||
        !write_reg(REG_SET_RESOLUTION, 0x01)) return false;
    current_cpi = (resolution + 1) * 50;
    return true;
}

static bool initialize_sensor(void) {
    if (!write_reg(REG_POWER_UP_RESET, 0x5A)) return false;
    wait_ms(5);
    if (!WRITE_SEQUENCE(power_up_1)) return false;

    uint8_t status = 0;
    for (uint8_t attempt = 0; attempt < 60; ++attempt) {
        wait_ms(1);
        if (!read_data(REG_INIT_STATUS, &status, 1)) return false;
        if (status == 0x80) break;
    }
    // The reference initialization specifies this fallback when 0x6C does not reach 0x80.
    if (status != 0x80 && !WRITE_SEQUENCE(power_up_2)) return false;
    if (!WRITE_SEQUENCE(power_up_3)) return false;

    uint8_t value;
    for (uint8_t reg = REG_MOTION; reg <= REG_DELTA_Y_H; ++reg) {
        if (!read_data(reg, &value, 1)) return false;
    }
    uint8_t product, inverse;
    if (!read_data(REG_PRODUCT_ID, &product, 1) || !read_data(REG_INV_PRODUCT_ID, &inverse, 1)) return false;
    if (product != 0x51 || inverse != 0xAE) {
        dprintf("PAW3395: invalid signature %02X/%02X\n", product, inverse);
        return false;
    }
    wait_us(100);
    if (!WRITE_SEQUENCE(high_performance)) return false;
    // High performance mode, 1 mm lift cutoff. Preserve unrelated lift-config bits.
    if (!write_reg(0x7F, 0x0C)) return false;
    bool ok = read_data(0x4E, &value, 1);
    if (ok) ok = write_reg(0x4E, value & ~0x02);
    if (!write_reg(0x7F, 0x00)) return false;
    return ok && configure_cpi(REALBALL_TRACKBALL_CPI);
}

void pointing_device_driver_init(void) {
    sensor_ready = false;
    current_cpi  = 0;
    // NCS must be HIGH before pulsing NRESET. GP15 belongs exclusively to this driver.
    gpio_write_pin_high(PAW3395_CS_PIN);
    gpio_set_pin_output(PAW3395_CS_PIN);
    gpio_write_pin_low(PAW3395_RESET_PIN);
    gpio_set_pin_output(PAW3395_RESET_PIN);
    wait_ms(1);
    gpio_write_pin_high(PAW3395_RESET_PIN);
    gpio_set_pin_input_high(PAW3395_MOTION_PIN);
    wait_ms(50);
    spi_init();
    // Reset the serial port with an NCS transition before the register reset.
    gpio_write_pin_low(PAW3395_CS_PIN);
    wait_us(1);
    gpio_write_pin_high(PAW3395_CS_PIN);
    wait_us(1);
    sensor_ready = initialize_sensor();
    if (!sensor_ready) dprintf("PAW3395: initialization failed\n");
}

uint16_t pointing_device_driver_get_cpi(void) {
    // Split transport queries this each scan; avoid extra SPI access.
    return current_cpi;
}

void pointing_device_driver_set_cpi(uint16_t cpi) {
    if (sensor_ready && !configure_cpi(cpi)) dprintf("PAW3395: CPI write failed\n");
}

static int16_t signed_delta(uint8_t low, uint8_t high) {
    uint16_t value = low | ((uint16_t)high << 8);
    return (value & 0x8000) ? (int32_t)value - 0x10000 : value;
}

report_mouse_t pointing_device_driver_get_report(report_mouse_t report) {
    report.x = report.y = 0;
    if (!sensor_ready || gpio_read_pin(PAW3395_MOTION_PIN)) return report;
    // One burst keeps both axes from the same sample (16-bit little endian).
    uint8_t data[12];
    if (!read_data(REG_MOTION_BURST, data, sizeof(data))) return report;
    if (!(data[0] & 0x80) || (data[0] & 0x08)) return report; // no motion / lifted
    int16_t x = signed_delta(data[2], data[3]);
    int16_t y = signed_delta(data[4], data[5]);
    report.x  = CONSTRAIN_HID_XY(x);
    report.y  = CONSTRAIN_HID_XY(y);
    return report;
}
