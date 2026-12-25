#pragma once

// The screen on the back of the radio, 64x128 upright, black and white. It belongs to the main screen: signal and
// battery above, one large sign with one word, what it is below. A filled shape is what matters now.
#include <stdbool.h>
#include <stdint.h>

#include "pod_rear_look.h"

#define POD_REAR_UNKNOWN 255U
#define POD_REAR_KEEP_MS 15000U  // the ESP32 tells it every 5 s

typedef struct {
    bool told;
    uint8_t percent, queue, unread;
    uint32_t at;
} pod_rear_t;

// Without the ESP32, as a relay on its own power, the pod knows nothing about texts. Returns true if it changed.
static inline bool pod_rear_forget(pod_rear_t* r, uint32_t now) {
    if (!r->told || now - r->at < POD_REAR_KEEP_MS) return false;
    r->told = false;
    r->percent = r->queue = r->unread = POD_REAR_UNKNOWN;
    return true;
}

static void pod_rear_put(u8g2_t* s, int y, const pod_picture_t* p) {
    u8g2_DrawXBM(s, 32 - p->w / 2, y, p->w, p->h, p->bits);
}

static void pod_rear_number(u8g2_t* s, uint16_t number, bool filled) {
    enum { top = 26, height = 46 };
    const pod_picture_t* digit[3];
    int n = 0, width = -2;
    do {
        digit[n] = &rear_digits[number % 10U];
        width += digit[n++]->w + 2;
    } while (number /= 10U);
    if (filled) {
        const int box = width + 16 < height ? height : width + 16;
        u8g2_DrawRBox(s, 32 - box / 2, top, box, height, 14);
        u8g2_SetDrawColor(s, 0);
    }
    for (int x = 32 - width / 2; n--; x += digit[n]->w + 2) {
        u8g2_DrawXBM(s, x, top + (height - digit[n]->h) / 2, digit[n]->w, digit[n]->h, digit[n]->bits);
    }
    u8g2_SetDrawColor(s, 1);
}

static void pod_rear_sign(u8g2_t* s, const pod_picture_t* p, bool filled) {
    if (filled) {
        u8g2_DrawDisc(s, 32, 49, 23, U8G2_DRAW_ALL);
        u8g2_SetDrawColor(s, 0);
    }
    pod_rear_put(s, 49 - p->h / 2, p);
    u8g2_SetDrawColor(s, 1);
}

static void pod_rear_draw(u8g2_t* s, const pod_rear_t* r, bool radio_ok, bool heard, int8_t rssi, uint16_t relayed) {
    u8g2_ClearBuffer(s);
    u8g2_SetBitmapMode(s, 1);

    const int bars = !radio_ok || !heard ? 0 : 1 + (rssi >= -115) + (rssi >= -100) + (rssi >= -85);
    for (int i = 0; i < 4; ++i) {
        const int h = i < bars ? 5 + i * 3 : 2;
        u8g2_DrawBox(s, 2 + i * 6, 14 - h, 4, h);
    }
    if (r->percent <= 100U) {
        u8g2_DrawRFrame(s, 33, 0, 26, 14, 3);
        u8g2_DrawRFrame(s, 34, 1, 24, 12, 2);
        u8g2_DrawBox(s, 59, 4, 3, 6);
        const int fill = (r->percent * 18 + 50) / 100;
        if (fill) u8g2_DrawBox(s, 37, 4, fill, 6);
    }

    const pod_picture_t* word = &rear_none;
    if (!radio_ok) {
        pod_rear_sign(s, &rear_off, true);
        word = &rear_broken;
    } else if (!r->told) {
        if (relayed) pod_rear_number(s, relayed > 999U ? 999U : relayed, false);
        else pod_rear_sign(s, &rear_hub, false);
        word = relayed ? &rear_relayed : &rear_alone;
    } else if (r->unread == POD_REAR_UNKNOWN) {
        pod_rear_sign(s, &rear_lock, false);
        word = &rear_locked;
    } else if (r->unread) {
        const uint8_t n = r->unread > 99U ? 99U : r->unread;
        pod_rear_number(s, n, true);
        word = n % 10U == 1U && n != 11U ? &rear_one : &rear_many;
    } else {
        pod_rear_sign(s, &rear_chat, false);
    }
    pod_rear_put(s, 80, word);

    if (r->told && r->queue && r->queue != POD_REAR_UNKNOWN) {
        u8g2_DrawRBox(s, 2, 104, 60, 24, 11);
        u8g2_SetDrawColor(s, 0);
        pod_rear_put(s, 110, &rear_sending);
        u8g2_SetDrawColor(s, 1);
    } else if (r->told) {
        pod_rear_put(s, 110, &rear_radio);
    }
    u8g2_SendBuffer(s);
}
