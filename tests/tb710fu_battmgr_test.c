/* SPDX-License-Identifier: BSD-2-Clause-Patent */
/* Host test for the TB710FU battery manager codec: a fake DSP answers the requests the codec makes, the codec's
 * snapshot is compared with the values that were answered. No hardware, no IOKit. Build and run:
 *   python3 scripts/check-tb710fu-power-host.py
 */
#include <assert.h>
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "../package/Tb710fuPower/Tb710fuBattmgr.h"

static int failures;

#define CHECK(cond) do { if (!(cond)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)

typedef struct {
    uint32_t opcode, property, value, result;
} Answer;

static const Answer kAnswers[] = {
    {TB710FU_BATTMGR_OP_BATTERY_GET, 0, 1, 0},          /* status: charging */
    {TB710FU_BATTMGR_OP_BATTERY_GET, 2, 1, 0},          /* present */
    {TB710FU_BATTMGR_OP_BATTERY_GET, 4, 7240, 0},       /* capacity 72.40 % */
    {TB710FU_BATTMGR_OP_BATTERY_GET, 7, 4265000, 0},    /* voltage 4265 mV */
    {TB710FU_BATTMGR_OP_BATTERY_GET, 9, (uint32_t)-1500000, 0},  /* current: discharge positive, -1500 mA means charging */
    {TB710FU_BATTMGR_OP_BATTERY_GET, 12, 2050, 0},      /* temperature 20.50 C */
    {TB710FU_BATTMGR_OP_BATTERY_GET, 14, 7100000, 0},   /* charge counter 7100 mAh */
    {TB710FU_BATTMGR_OP_BATTERY_GET, 20, 0, 0},         /* time to empty: none */
    {TB710FU_BATTMGR_OP_BATTERY_GET, 19, 3600, 0},      /* time to full 60 min */
    {TB710FU_BATTMGR_OP_BATTERY_GET, 17, 9800000, 0},   /* full 9800 mAh */
    {TB710FU_BATTMGR_OP_BATTERY_GET, 16, 9900000, 0},   /* design 9900 mAh */
    {TB710FU_BATTMGR_OP_BATTERY_GET, 15, 172, 0},       /* cycles */
    {TB710FU_BATTMGR_OP_BATTERY_GET, 3, 1, 0},          /* charge type */
    {TB710FU_BATTMGR_OP_BATTERY_GET, 10, 3000000, 0},   /* charge control limit 3000 mA */
    {TB710FU_BATTMGR_OP_BATTERY_GET, 11, 9000000, 0},   /* its maximum 9000 mA */
    {TB710FU_BATTMGR_OP_USB_GET, 0, 1, 0},              /* USB online */
    {TB710FU_BATTMGR_OP_USB_GET, 6, 6, 0},              /* USB type: PD */
    {TB710FU_BATTMGR_OP_USB_GET, 1, 9000000, 0},        /* 9 V */
    {TB710FU_BATTMGR_OP_USB_GET, 3, 2000000, 0},        /* 2 A */
    {TB710FU_BATTMGR_OP_USB_GET, 7, 6, 0},              /* adapter type */
    {TB710FU_BATTMGR_OP_USB_GET, 5, 2000000, 0},        /* input current limit */
    {TB710FU_BATTMGR_OP_USB_GET, 4, 3000000, 0},        /* port's most */
};

static void frame(uint8_t out[24], uint32_t opcode, uint32_t property, uint32_t value, uint32_t result)
{
    memset(out, 0, 24);
    out[0] = (uint8_t)TB710FU_BATTMGR_OWNER; out[1] = (uint8_t)(TB710FU_BATTMGR_OWNER >> 8);
    out[4] = (uint8_t)TB710FU_BATTMGR_TYPE_REQUEST;
    out[8] = (uint8_t)opcode;
    out[12] = (uint8_t)property;
    out[16] = (uint8_t)value; out[17] = (uint8_t)(value >> 8); out[18] = (uint8_t)(value >> 16); out[19] = (uint8_t)(value >> 24);
    out[20] = (uint8_t)result; out[21] = (uint8_t)(result >> 8); out[22] = (uint8_t)(result >> 16); out[23] = (uint8_t)(result >> 24);
}

static uint32_t get32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

/* Answers one request; returns the codec's result, or -1 when no request was due. */
static int answer(Tb710fuBattmgr *bm, int dropCapacity)
{
    uint8_t out[TB710FU_BATTMGR_REQUEST_BYTES];
    const uint32_t n = tb710fu_battmgr_next(bm, out);
    if (!n) return -1;
    CHECK(n == TB710FU_BATTMGR_REQUEST_BYTES);
    CHECK(get32(out) == TB710FU_BATTMGR_OWNER);
    CHECK(get32(out + 4) == TB710FU_BATTMGR_TYPE_REQUEST);
    const uint32_t opcode = get32(out + 8), property = get32(out + 16);
    if (opcode == TB710FU_BATTMGR_OP_USB_SET) {
        CHECK(property == 5);
        uint8_t reply[24];
        frame(reply, opcode, 5, 0, 0);
        return tb710fu_battmgr_receive(bm, reply, 24);
    }
    const Answer *found = NULL;
    for (unsigned i = 0; i < sizeof kAnswers / sizeof kAnswers[0]; ++i) {
        if (kAnswers[i].opcode == opcode && kAnswers[i].property == property) { found = &kAnswers[i]; break; }
    }
    CHECK(found != NULL);
    if (!found) return -1;
    uint8_t reply[24];
    const int capacity = opcode == TB710FU_BATTMGR_OP_BATTERY_GET && property == 4;
    frame(reply, opcode, property, found->value, capacity && dropCapacity ? 1 : found->result);
    return tb710fu_battmgr_receive(bm, reply, 24);
}

static void runCycle(Tb710fuBattmgr *bm, int dropCapacity)
{
    for (unsigned guard = 0; guard < 64; ++guard) {
        const int r = answer(bm, dropCapacity);
        if (r < 0) break;
        if (r == BmCycleDone) return;
    }
    CHECK(0 && "cycle did not finish");
}

static void test_full_cycle(void)
{
    Tb710fuBattmgr bm;
    tb710fu_battmgr_init(&bm);
    tb710fu_battmgr_refresh(&bm, 1);
    runCycle(&bm, 0);
    CHECK(bm.cycles_done == 1);
    CHECK(bm.responses == sizeof kAnswers / sizeof kAnswers[0]);

    Tb710fuBatterySnapshot s;
    memset(&s, 0, sizeof s);
    tb710fu_battmgr_snapshot(&bm, &s);
    CHECK(s.present == 1);
    CHECK(s.external == 1);
    CHECK(s.charging == 1);
    CHECK(s.fully_charged == 0);
    CHECK(s.critical == 0);
    CHECK(s.percent == 72);
    CHECK(s.charge_known == 1);
    CHECK(s.voltage_mv == 4265);
    CHECK(s.current_ma == 1500);           /* the firmware's discharge-positive value negated */
    CHECK(s.temperature_valid == 1);
    CHECK(s.temperature == 2050);
    CHECK(s.raw_mah == 7100);
    CHECK(s.full_mah == 9800);
    CHECK(s.design_mah == 9900);
    CHECK(s.cycles == 172);
    CHECK(s.time_to_full_min == 60);
    CHECK(s.time_to_empty_min == -1);
    CHECK(s.adapter_type == 6);
    CHECK(s.adapter_mv == 9000);
    CHECK(s.adapter_ma == 2000);
    CHECK(s.usb_power_valid && s.battery_power_valid && s.source_watts == -1);
    CHECK(s.ctrl_limit_ua == 3000000);
}

static void test_unknown_capacity(void)
{
    Tb710fuBattmgr bm;
    tb710fu_battmgr_init(&bm);
    tb710fu_battmgr_refresh(&bm, 1);
    runCycle(&bm, 1);  /* BATT_CAPACITY failed; do not publish a spurious 0%. */
    Tb710fuBatterySnapshot s;
    tb710fu_battmgr_snapshot(&bm, &s);
    CHECK(!s.charge_known);
}

static void test_measured_power(void)
{
    Tb710fuBattmgr bm;
    Tb710fuBatterySnapshot s;
    tb710fu_battmgr_init(&bm);
    tb710fu_battmgr_refresh(&bm, 1);
    runCycle(&bm, 0);
    /* Wall PD: neither zero watts nor the 3 A maximum is a measurement. */
    bm.value[BmUsbVoltage] = 8563000;
    bm.value[BmUsbCurrent] = 0;
    bm.value[BmUsbLimit] = 200000;
    bm.value[BmVoltage] = 4129000;
    bm.value[BmCurrent] = -4823000;
    tb710fu_battmgr_snapshot(&bm, &s);
    CHECK(s.charging && s.battery_power_valid && s.current_ma == 4823);
    CHECK(s.adapter_mv == 8563 && !s.usb_power_valid && s.usb_max_ua == 3000000);
    CHECK(s.source_watts == -1 && s.pd_verified == -1 && s.input_suspended == -1);
    /* SDP: input is positive while the battery discharges. */
    bm.value[BmUsbAdapter] = 1;
    bm.value[BmUsbVoltage] = 4963000;
    bm.value[BmUsbCurrent] = 353000;
    bm.value[BmCurrent] = 1524000;
    tb710fu_battmgr_snapshot(&bm, &s);
    CHECK(s.external && !s.charging && s.current_ma == -1524 && s.battery_power_valid);
    CHECK(s.usb_power_valid && s.adapter_ma == 353 && s.adapter_mv == 4963);
    bm.valid &= ~((1u << BmUsbOnline) | (1u << BmCurrent));
    tb710fu_battmgr_snapshot(&bm, &s);
    CHECK(s.external_known && s.external && !s.usb_power_valid && !s.battery_power_valid);
}

static void test_pd_input_and_net_discharge(void)
{
    Tb710fuBattmgr bm;
    Tb710fuBatterySnapshot s;
    tb710fu_battmgr_init(&bm);
    tb710fu_battmgr_refresh(&bm, 1);
    runCycle(&bm, 0);
    bm.value[BmUsbType] = 1;  /* USB class differs from the adapter type. */
    bm.value[BmUsbCurrent] = 500000;
    bm.value[BmUsbMax] = 500000;
    bm.value[BmUsbLimit] = 500000;
    bm.value[BmCurrent] = 700000;
    tb710fu_battmgr_snapshot(&bm, &s);
    CHECK(s.external && !s.charging && s.current_ma == -700);
    CHECK(s.adapter_type == 6 && s.source_watts == -1);
    CHECK(s.adapter_ma == 500 && s.usb_max_ua == 500000 && s.usb_limit_ua == 500000);
    CHECK(s.pd_verified == -1);

    bm.value[BmCurrent] = -700000;
    tb710fu_battmgr_snapshot(&bm, &s);
    CHECK(s.charging);  /* Standard PD can charge without vendor verification. */
    CHECK(s.charging && s.input_suspended == -1);
}

static void test_error_retention_and_timeout(void)
{
    /* Cycle A: the charger is unplugged (USB online 0, status 2). */
    Tb710fuBattmgr bm;
    tb710fu_battmgr_init(&bm);
    tb710fu_battmgr_refresh(&bm, 1);
    for (unsigned guard = 0; guard < 64; ++guard) {
        uint8_t out[TB710FU_BATTMGR_REQUEST_BYTES];
        const uint32_t n = tb710fu_battmgr_next(&bm, out);
        if (!n) break;
        const uint32_t opcode = get32(out + 8), property = get32(out + 16);
        const Answer *found = NULL;
        for (unsigned i = 0; i < sizeof kAnswers / sizeof kAnswers[0]; ++i)
            if (kAnswers[i].opcode == opcode && kAnswers[i].property == property) { found = &kAnswers[i]; break; }
        CHECK(found != NULL);
        if (!found) break;
        uint32_t value = found->value;
        if (opcode == TB710FU_BATTMGR_OP_USB_GET && property == 0) value = 0;  /* unplugged */
        if (opcode == TB710FU_BATTMGR_OP_BATTERY_GET && property == 0) value = 2;  /* discharging */
        uint8_t reply[24];
        frame(reply, opcode, property, value, 0);
        if (tb710fu_battmgr_receive(&bm, reply, 24) == BmCycleDone) break;
    }
    CHECK(bm.cycles_done == 1);
    Tb710fuBatterySnapshot a;
    memset(&a, 0, sizeof a);
    tb710fu_battmgr_snapshot(&bm, &a);
    CHECK(a.external_known == 1);
    CHECK(a.external == 0);
    CHECK(a.charging == 0);

    /* Cycle B: the USB-online request is never answered and the owner's timer gives up on it. The known
     * disconnect must survive: a timed-out field is unknown, not a disconnect. */
    tb710fu_battmgr_refresh(&bm, 0);
    unsigned skipped = 0;
    for (unsigned guard = 0; guard < 96; ++guard) {
        uint8_t out[TB710FU_BATTMGR_REQUEST_BYTES];
        const uint32_t n = tb710fu_battmgr_next(&bm, out);
        if (!n) break;
        const uint32_t opcode = get32(out + 8), property = get32(out + 16);
        if (opcode == TB710FU_BATTMGR_OP_USB_GET && property == 0 && !skipped) {
            skipped = 1;
            tb710fu_battmgr_timeout(&bm);   /* the field is skipped, the cycle continues */
            CHECK(bm.last_timeout == BmUsbOnline);
            continue;
        }
        const Answer *found = NULL;
        for (unsigned i = 0; i < sizeof kAnswers / sizeof kAnswers[0]; ++i)
            if (kAnswers[i].opcode == opcode && kAnswers[i].property == property) { found = &kAnswers[i]; break; }
        CHECK(found != NULL);
        if (!found) break;
        uint8_t reply[24];
        frame(reply, opcode, property, found->value, 0);
        if (tb710fu_battmgr_receive(&bm, reply, 24) == BmCycleDone) break;
    }
    CHECK(skipped == 1);
    CHECK(bm.cycles_done == 2);
    CHECK(bm.timeouts >= 1);
    Tb710fuBatterySnapshot s;
    memset(&s, 0, sizeof s);
    tb710fu_battmgr_snapshot(&bm, &s);
    CHECK(s.external_known == 1);
    CHECK(s.external == 0);   /* the earlier disconnect survived the timeout */
    CHECK(s.status_known == 1);
}

static void test_notification_and_enable(void)
{
    Tb710fuBattmgr bm;
    tb710fu_battmgr_init(&bm);
    uint8_t enable[TB710FU_BATTMGR_ENABLE_BYTES];
    CHECK(tb710fu_battmgr_enable_request(enable) == TB710FU_BATTMGR_ENABLE_BYTES);
    CHECK(get32(enable + 8) == TB710FU_BATTMGR_OP_REQUEST_NOTIFICATION);
    CHECK(get32(enable + 20) == 1);
    CHECK(get32(enable + 24) == 100);
    uint8_t reply[24];
    frame(reply, TB710FU_BATTMGR_OP_REQUEST_NOTIFICATION, 0, 0, 0);
    CHECK(tb710fu_battmgr_receive(&bm, reply, 24) == BmEnabled);
    CHECK(bm.enabled == 1);

    frame(reply, TB710FU_BATTMGR_OP_NOTIFICATION, 0, 0, 0);
    reply[4] = (uint8_t)TB710FU_BATTMGR_TYPE_NOTIFY;
    CHECK(tb710fu_battmgr_receive(&bm, reply, 24) == BmNotified);
    CHECK(bm.notifications == 1);
    CHECK(bm.cursor == 0);  /* a notification starts the cycle at once */
}

static void test_notification_info_is_slow(void)
{
    Tb710fuBattmgr bm;
    tb710fu_battmgr_init(&bm);
    bm.valid = 1u << BmFull;  /* the slow set is known, so an ordinary cycle skips it */
    tb710fu_battmgr_refresh(&bm, 0);
    CHECK(bm.slow_due == 0);
    uint8_t note[24];
    frame(note, TB710FU_BATTMGR_OP_NOTIFICATION, 0, 0, 0);
    note[4] = (uint8_t)TB710FU_BATTMGR_TYPE_NOTIFY;
    note[12] = 0x81;  /* battery information changed: model, design/full capacity, cycle count */
    CHECK(tb710fu_battmgr_receive(&bm, note, 16) == BmNotified);
    CHECK(bm.refresh_wanted == 2);  /* the cycle that follows also reads the slow fields */
    note[12] = 0x80;
    CHECK(tb710fu_battmgr_receive(&bm, note, 16) == BmNotified);
    CHECK(bm.refresh_wanted == 2);
    /* a status notification (0x80) asks for an ordinary cycle only */
    bm.refresh_wanted = 0;
    note[12] = 0x80;
    CHECK(tb710fu_battmgr_receive(&bm, note, 16) == BmNotified);
    CHECK(bm.refresh_wanted == 1);
}

static void test_ignores_foreign_and_malformed(void)
{
    Tb710fuBattmgr bm;
    tb710fu_battmgr_init(&bm);
    uint8_t foreign[24] = {0};
    foreign[0] = 9;  /* not owner 32778 */
    CHECK(tb710fu_battmgr_receive(&bm, foreign, 24) == BmIgnored);
    uint8_t tiny[4] = {0};
    CHECK(tb710fu_battmgr_receive(&bm, tiny, 4) == BmIgnored);
    uint8_t usbAnswer[24];
    frame(usbAnswer, TB710FU_BATTMGR_OP_USB_GET, 5, 0, 0);
    CHECK(tb710fu_battmgr_receive(&bm, usbAnswer, 24) == BmIgnored);  /* nothing in flight */
    CHECK(bm.ignored == 3);
}

static void test_input_limit_policy(void)
{
    Tb710fuBattmgr bm;
    tb710fu_battmgr_init(&bm);
    bm.sdp_limit_ua = 900000;  /* usb-sdp-ma=900 */
    tb710fu_battmgr_refresh(&bm, 0);
    runCycle(&bm, 0);
    /* the answered limit is 2 A, above 900 mA, so nothing is due */
    CHECK(bm.limit_due == 0);
    CHECK(bm.limit_sets == 0);

    Tb710fuBattmgr low;
    tb710fu_battmgr_init(&low);
    low.sdp_limit_ua = 900000;
    tb710fu_battmgr_refresh(&low, 0);
    for (unsigned guard = 0; guard < 64; ++guard) {
        uint8_t out[TB710FU_BATTMGR_REQUEST_BYTES];
        const uint32_t n = tb710fu_battmgr_next(&low, out);
        if (!n) break;
        if (get32(out + 8) == TB710FU_BATTMGR_OP_USB_SET) {
            uint8_t reply[24];
            frame(reply, TB710FU_BATTMGR_OP_USB_SET, 5, 0, 0);
            CHECK(tb710fu_battmgr_receive(&low, reply, 24) == BmAnswer);
            continue;
        }
        const uint32_t opcode = get32(out + 8), property = get32(out + 16);
        const Answer *found = NULL;
        for (unsigned i = 0; i < sizeof kAnswers / sizeof kAnswers[0]; ++i)
            if (kAnswers[i].opcode == opcode && kAnswers[i].property == property) { found = &kAnswers[i]; break; }
        CHECK(found != NULL);
        if (!found) break;
        uint8_t reply[24];
        /* SDP with a 500 mA limit: the policy must ask for 900 mA */
        uint32_t value = found->value;
        if (property == 6 || property == 7) value = 1;  /* SDP adapter */
        if (property == 5) value = 500000;
        frame(reply, opcode, property, value, 0);
        tb710fu_battmgr_receive(&low, reply, 24);
        if (low.limit_due) break;
    }
    CHECK(low.limit_due == 900000 || low.limit_sets > 0);
}

static void test_zero_limit_never_writes(void)
{
    Tb710fuBattmgr bm;
    tb710fu_battmgr_init(&bm);
    tb710fu_battmgr_refresh(&bm, 0);
    runCycle(&bm, 0);
    uint8_t out[TB710FU_BATTMGR_REQUEST_BYTES];
    CHECK(tb710fu_battmgr_next(&bm, out) == 0);
    CHECK(bm.limit_due == 0);
    CHECK(bm.limit_sets == 0);
}

/* A DSP that keeps the charge current limit it is given. */
typedef struct {
    int capacity, online, max, fcc;
    int holds, restores, refuse, drop, blind;  /* writes seen; answer writes with an error; or not; no capacity */
} Dsp;

static void dspCycle(Tb710fuBattmgr *bm, Dsp *d)
{
    tb710fu_battmgr_refresh(bm, 0);
    for (unsigned guard = 0; guard < 200; ++guard) {
        uint8_t out[TB710FU_BATTMGR_REQUEST_BYTES], reply[24];
        if (!tb710fu_battmgr_next(bm, out)) return;
        const uint32_t opcode = get32(out + 8), property = get32(out + 16), sent = get32(out + 20);
        if (opcode == TB710FU_BATTMGR_OP_BATTERY_SET) {
            CHECK(property == 10);
            CHECK(sent == 0 || sent == (uint32_t)d->max);
            if (sent) d->restores++; else d->holds++;
            if (d->drop) {tb710fu_battmgr_timeout(bm); continue;}
            if (!d->refuse) d->fcc = (int)sent;
            frame(reply, opcode, 10, sent, d->refuse ? 5 : 0);
            CHECK(tb710fu_battmgr_receive(bm, reply, 24) == BmAnswer);
            continue;
        }
        uint32_t value = 0, result = 0;
        for (unsigned i = 0; i < sizeof kAnswers / sizeof kAnswers[0]; ++i)
            if (kAnswers[i].opcode == opcode && kAnswers[i].property == property) value = kAnswers[i].value;
        if (opcode == TB710FU_BATTMGR_OP_BATTERY_GET) {
            if (property == 4) {value = (uint32_t)d->capacity; result = d->blind ? 1 : 0;}
            if (property == 9) value = d->online && d->fcc ? (uint32_t)-1500000 : 0;
            if (property == 10) value = (uint32_t)d->fcc;
            if (property == 11) value = (uint32_t)d->max;
        } else if (property == 0) {
            value = (uint32_t)d->online;
        }
        frame(reply, opcode, property, value, result);
        tb710fu_battmgr_receive(bm, reply, 24);
    }
    CHECK(0 && "requests never end");
}

static Tb710fuBatterySnapshot shot(const Tb710fuBattmgr *bm)
{
    Tb710fuBatterySnapshot s;
    memset(&s, 0, sizeof s);
    tb710fu_battmgr_snapshot(bm, &s);
    return s;
}

static void test_charge_limit_band(void)
{
    Tb710fuBattmgr bm;
    Dsp d = {.capacity = 7900, .online = 1, .max = 9000000, .fcc = 9000000};
    tb710fu_battmgr_init(&bm);
    CHECK(tb710fu_battmgr_set_charge_limit(&bm, 49) == -1);
    CHECK(tb710fu_battmgr_set_charge_limit(&bm, 100) == -1);
    CHECK(bm.charge_limit == 0);
    CHECK(tb710fu_battmgr_set_charge_limit(&bm, 80) == 0);
    dspCycle(&bm, &d);
    CHECK(d.holds == 0 && d.restores == 0 && shot(&bm).charging);
    d.capacity = 8000;
    dspCycle(&bm, &d);
    CHECK(d.holds == 1 && d.fcc == 0);
    CHECK(shot(&bm).charge_held && !shot(&bm).charging && !shot(&bm).fully_charged && shot(&bm).external);
    d.capacity = 7501;  /* inside the band: stays held, and nothing is written again */
    dspCycle(&bm, &d);
    dspCycle(&bm, &d);
    CHECK(d.holds == 1 && d.restores == 0 && d.fcc == 0);
    d.capacity = 7500;
    dspCycle(&bm, &d);
    CHECK(d.restores == 1 && d.fcc == 9000000 && !shot(&bm).charge_held && shot(&bm).charging);
    d.capacity = 7999;  /* on the way up the band does not hold */
    dspCycle(&bm, &d);
    CHECK(d.holds == 1 && d.restores == 1);
    d.capacity = 8000;
    dspCycle(&bm, &d);
    CHECK(d.holds == 2 && d.fcc == 0);
    d.online = 0;  /* unplugged: the next charger must find the battery free */
    dspCycle(&bm, &d);
    CHECK(d.restores == 2 && d.fcc == 9000000 && !shot(&bm).charge_held);
    d.online = 1;
    dspCycle(&bm, &d);
    CHECK(d.holds == 3);
    CHECK(tb710fu_battmgr_set_charge_limit(&bm, 0) == 0);  /* turned off while held */
    dspCycle(&bm, &d);
    CHECK(d.restores == 3 && d.fcc == 9000000);
    dspCycle(&bm, &d);
    CHECK(d.holds == 3 && d.restores == 3);
}

static void test_charge_limit_off_never_writes(void)
{
    Tb710fuBattmgr bm;
    Dsp d = {.capacity = 9900, .online = 1, .max = 9000000, .fcc = 0};  /* not ours to change */
    uint8_t out[TB710FU_BATTMGR_REQUEST_BYTES];
    tb710fu_battmgr_init(&bm);
    dspCycle(&bm, &d);
    CHECK(d.holds == 0 && d.restores == 0);
    CHECK(tb710fu_battmgr_release_request(&bm, out) == 0);
}

static void test_charge_limit_needs_a_way_back(void)
{
    Tb710fuBattmgr bm;
    Dsp d = {.capacity = 9000, .online = 1, .max = 0, .fcc = 9000000};
    tb710fu_battmgr_init(&bm);
    tb710fu_battmgr_set_charge_limit(&bm, 80);
    dspCycle(&bm, &d);
    CHECK(d.holds == 0 && d.restores == 0);
}

static void test_charge_limit_failures(void)
{
    Tb710fuBattmgr bm;
    Dsp d = {.capacity = 8500, .online = 1, .max = 9000000, .fcc = 9000000, .refuse = 1};
    tb710fu_battmgr_init(&bm);
    tb710fu_battmgr_set_charge_limit(&bm, 80);
    for (int i = 0; i < 10; ++i) dspCycle(&bm, &d);
    CHECK(d.holds == 3 && !shot(&bm).charge_held);  /* refused: not repeated for ever, not claimed */
    d.capacity = 7000;
    for (int i = 0; i < 5; ++i) dspCycle(&bm, &d);
    CHECK(d.restores >= 5);  /* a release is */
    d.refuse = 0;
    dspCycle(&bm, &d);
    const int restores = d.restores;
    dspCycle(&bm, &d);
    CHECK(d.restores == restores && !bm.charge_dirty);

    /* the hold is applied but its answer is lost: still undone later */
    d.capacity = 8500; d.drop = 1;
    dspCycle(&bm, &d);
    CHECK(bm.charge_dirty && !shot(&bm).charge_held);
    d.drop = 0; d.fcc = 0;
    tb710fu_battmgr_set_charge_limit(&bm, 0);
    dspCycle(&bm, &d);
    CHECK(d.fcc == 9000000 && !bm.charge_dirty);
}

static void test_charge_limit_channel_loss_and_shutdown(void)
{
    Tb710fuBattmgr bm;
    uint8_t out[TB710FU_BATTMGR_REQUEST_BYTES];
    Dsp d = {.capacity = 8000, .online = 1, .max = 9000000, .fcc = 9000000};
    tb710fu_battmgr_init(&bm);
    bm.sdp_limit_ua = 900000;
    tb710fu_battmgr_set_charge_limit(&bm, 80);
    dspCycle(&bm, &d);
    CHECK(d.fcc == 0);
    /* the DSP restarts with its own value; in the band the hold comes back */
    tb710fu_battmgr_reset(&bm);
    CHECK(bm.charge_limit == 80 && bm.sdp_limit_ua == 900000 && bm.charge_dirty && !bm.valid);
    d.fcc = 9000000; d.capacity = 7800;
    dspCycle(&bm, &d);
    CHECK(d.fcc == 0 && d.holds == 2);
    /* the DSP kept the hold and the charger went away meanwhile */
    tb710fu_battmgr_reset(&bm);
    d.online = 0;
    dspCycle(&bm, &d);
    CHECK(d.fcc == 9000000);
    d.online = 1; d.capacity = 8000;
    dspCycle(&bm, &d);
    CHECK(d.fcc == 0);
    /* readings missing: a few cycles are ignored, then the hold ends */
    d.blind = 1;
    for (int i = 0; i < 3; ++i) dspCycle(&bm, &d);
    CHECK(d.fcc == 0);
    dspCycle(&bm, &d);
    CHECK(d.fcc == 9000000);
    d.blind = 0;
    dspCycle(&bm, &d);
    CHECK(d.fcc == 0);
    CHECK(tb710fu_battmgr_release_request(&bm, out) == TB710FU_BATTMGR_REQUEST_BYTES);
    CHECK(get32(out + 8) == TB710FU_BATTMGR_OP_BATTERY_SET && get32(out + 16) == 10 && get32(out + 20) == 9000000);
}

static void test_charge_limit_firmware_takes_it_back(void)
{
    Tb710fuBattmgr bm;
    Dsp d = {.capacity = 9000, .online = 1, .max = 9000000, .fcc = 9000000};
    tb710fu_battmgr_init(&bm);
    tb710fu_battmgr_set_charge_limit(&bm, 80);
    for (int i = 0; i < 8; ++i) {
        dspCycle(&bm, &d);
        d.fcc = 9000000;
    }
    CHECK(d.holds == 3);
}

int main(void)
{
    printf("TB710FU battery codec host test\n");
    test_full_cycle();
    test_unknown_capacity();
    test_measured_power();
    test_pd_input_and_net_discharge();
    test_error_retention_and_timeout();
    test_notification_and_enable();
    test_notification_info_is_slow();
    test_ignores_foreign_and_malformed();
    test_input_limit_policy();
    test_zero_limit_never_writes();
    test_charge_limit_band();
    test_charge_limit_off_never_writes();
    test_charge_limit_needs_a_way_back();
    test_charge_limit_failures();
    test_charge_limit_channel_loss_and_shutdown();
    test_charge_limit_firmware_takes_it_back();
    if (failures) {
        printf("result: %d check(s) failed\n", failures);
        return 1;
    }
    printf("result: all checks passed\n");
    return 0;
}
