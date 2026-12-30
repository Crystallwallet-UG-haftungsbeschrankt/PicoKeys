// SPDX-License-Identifier: AGPL-3.0-only
// RP2350 / Pico 2, one core. USB callbacks only assemble packets or signal
// cancellation. Commands and session teardown run outside TinyUSB's callbacks.
#include "pk.h"
#include "hid.h"
#include "button.h"
#include "pico/stdlib.h"
#include "hardware/structs/io_qspi.h"
#include "hardware/structs/sio.h"
#include "hardware/sync.h"
#include "tusb.h"

#if !PICO_RP2350
#error "PicoKeys 2 requires an RP2350"
#endif

enum { SAMPLE_MS = 2, PRESENCE_MS = 30000 };
static bool started, clear_session, mounted;
static pk_button idle_button;
static pk_led led;
static uint32_t idle_sample;

uint32_t pk_now(void) {
    return (uint32_t)(time_us_64() / 1000u);
}

// BOOTSEL grounds the flash chip-select. Temporarily release just that driver
// and sample the RP2350 QSPI_CSN input. No XIP fetches, IRQs, DMA from flash
// or second-core execution may occur until the original control word is back.
static bool __no_inline_not_in_flash_func(sample_bootsel)(void) {
    uint32_t irq = save_and_disable_interrupts();
    io_rw_32 *ctrl = &io_qspi_hw->io[1].ctrl;
    uint32_t previous = *ctrl;
    __dsb();
    *ctrl = (previous & ~IO_QSPI_GPIO_QSPI_SS_CTRL_OEOVER_BITS) |
            (IO_QSPI_GPIO_QSPI_SS_CTRL_OEOVER_VALUE_DISABLE << IO_QSPI_GPIO_QSPI_SS_CTRL_OEOVER_LSB);
    __dsb();
    for (volatile unsigned i = 0; i < 300; ++i) { }
    bool down = (sio_hw->gpio_hi_in & SIO_GPIO_HI_IN_QSPI_CSN_BITS) == 0;
    *ctrl = previous;
    __dsb();
    __isb();
    restore_interrupts(irq);
    return down;
}

static void invalidate_usb_session(bool online) {
    pk_hid_reset();
    idle_button = (pk_button){0};
    clear_session = true;
    led = (pk_led){0};
    gpio_put(PICO_DEFAULT_LED_PIN, online);
}

void tud_mount_cb(void) {
    // A USB bus reset can reconfigure the device without tud_umount_cb.
    invalidate_usb_session(true);
    mounted = true;
}

void tud_umount_cb(void) {
    mounted = false;
    invalidate_usb_session(false);
}

void tud_suspend_cb(bool remote_wakeup_en) {
    (void)remote_wakeup_en;
    invalidate_usb_session(false);
}

void tud_resume_cb(void) {
    gpio_put(PICO_DEFAULT_LED_PIN, mounted);
}

void tud_hid_set_report_cb(uint8_t instance, uint8_t id, hid_report_type_t type,
                           const uint8_t *data, uint16_t len) {
    if (instance == 0 && id == 0 && type == HID_REPORT_TYPE_OUTPUT && tud_ready()) {
        pk_hid_receive(data, len, pk_now());
    }
}

uint16_t tud_hid_get_report_cb(uint8_t instance, uint8_t id, hid_report_type_t type,
                              uint8_t *buffer, uint16_t len) {
    // No CTAP replies or stored presses via EP0. An idle companion reads zeros.
    if (instance != 1 || id != 0 || type != HID_REPORT_TYPE_INPUT || len < 8) return 0;
    memset(buffer, 0, 8);
    return 8;
}

static bool service(bool waiting) {
    tud_task_ext(0, false);
    if (mounted && !tud_mounted()) {
        mounted = false;
        invalidate_usb_session(false);
    }
    if (!tud_ready() || clear_session) return false;
    uint32_t now = pk_now();
    bool active = pk_hid_poll(now, waiting);
    if (tud_hid_n_ready(0)) {
        uint8_t frame[PK_HID_FRAME];
        if (pk_hid_peek(frame)) {
            if (tud_hid_n_report(0, 0, frame, sizeof frame)) pk_hid_sent(now);
            pk_wipe(frame, sizeof frame);
        }
    }
    gpio_put(PICO_DEFAULT_LED_PIN, pk_led_level(&led, now, waiting, pk_hid_winking(now)));
    return active;
}

bool pk_poll(void) {
    return !started || service(false);
}

uint8_t pk_presence(void) {
    pk_button prompt = {0};
    uint32_t start = pk_now(), sampled = start - SAMPLE_MS;
    for (;;) {
        if (!service(true)) return 0x2d;
        uint32_t now = pk_now();
        if (now - start >= PRESENCE_MS) return 0x2f;
        if (now - sampled >= SAMPLE_MS) {
            sampled = now;
            if (pk_button_sample(&prompt, sample_bootsel(), now))
                return service(false) ? 0 : 0x2d;
        }
        tight_loop_contents();
    }
}

static void notify_companion(void) {
    static const uint8_t press[8] = {'P', 'K', '2', 1, 0, 0, 0, 0};
    uint32_t now = pk_now();
    if (now - idle_sample < SAMPLE_MS) return;
    idle_sample = now;
    if (pk_button_sample(&idle_button, sample_bootsel(), now) && tud_hid_n_ready(1))
        (void)tud_hid_n_report(1, 0, press, sizeof press);
}

int main(void) {
    gpio_init(PICO_DEFAULT_LED_PIN);
    gpio_set_dir(PICO_DEFAULT_LED_PIN, GPIO_OUT);
    gpio_put(PICO_DEFAULT_LED_PIN, true);
    // An unreadable store remains locked; only CTAP's explicit reset may erase it.
    (void)vault_init();
    const tusb_rhport_init_t port = { .role = TUSB_ROLE_DEVICE, .speed = TUSB_SPEED_FULL };
    if (!tusb_init(0, &port)) {
        for (;;) {
            gpio_put(PICO_DEFAULT_LED_PIN, (pk_now() / 500u) % 2 == 0);
            tight_loop_contents();
        }
    }
    started = true;
    uint32_t last_tick = pk_now();
    for (;;) {
        (void)service(false);
        if (clear_session) {
            pk_ctap_clear();
            clear_session = false;
        }
        // The CTAP application is idle here even if HID is buffering a fragmented
        // message. Expire sessions and the reset window regardless of USB traffic.
        uint32_t now = pk_now();
        if (now - last_tick >= 10u) {
            last_tick = now;
            pk_pin_tick();
        }
        if (tud_ready()) {
            if (pk_hid_idle()) {
                notify_companion();
            } else {
                idle_button = (pk_button){0};
                pk_hid_process(pk_now());
            }
        }
        tight_loop_contents();
    }
}
