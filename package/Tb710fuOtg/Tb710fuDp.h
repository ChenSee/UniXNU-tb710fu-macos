// SPDX-License-Identifier: BSD-2-Clause-Patent
// USB-C DisplayPort source (Tb710fuDp.cpp), its external framebuffer and the shared QMP PHY.
// Origin: breezeczz/UniXNU-caihong drivers/PadDp/PadDp.h.
#pragma once

#include <stdint.h>

struct Tb710fuDpTiming {
    uint32_t pixelClockKhz; // e.g. 148500 for 1080p60
    uint16_t hActive;
    uint16_t hBlank;
    uint16_t hFrontPorch;
    uint16_t hSyncWidth;
    uint16_t vActive;
    uint16_t vBlank;
    uint16_t vFrontPorch;
    uint16_t vSyncWidth;
    uint16_t refreshHz; // rounded
    uint8_t hSyncNeg;   // 1 = active low
    uint8_t vSyncNeg;   // 1 = active low
    uint8_t preferred;  // the EDID's first detailed timing
};

typedef void (*Tb710fuDpHotplugCb)(bool connected, void *ctx);

extern "C" {
// Reads tb710fu-dp (0 off, 1 link and test picture, 2 external desktop) and starts the worker.
void tb710fu_dp_start(void);
// From the battery driver's work loop, for each changed AltMode notification.
void tb710fu_dp_altmode_update(uint8_t port, uint8_t orientation, uint8_t mux_ctrl, uint16_t svid,
                               uint8_t pin_assignment, uint8_t hpd_state, uint8_t hpd_irq);
// The newest AltMode lane mux: -1 driver off, 0 none, 2 four DP lanes, 3 USB3 and two DP lanes.
int tb710fu_dp_pending_mux(void);
int tb710fu_dp_set_control(int cmd);

// For the external framebuffer.
bool tb710fu_dp_is_ready(void);
unsigned tb710fu_dp_get_edid(uint8_t *out, unsigned maxBytes);
unsigned tb710fu_dp_get_modes(Tb710fuDpTiming *out, unsigned maxModes);
bool tb710fu_dp_get_active_mode(Tb710fuDpTiming *out);
void tb710fu_dp_get_identity(char mfgOut[4], uint16_t *prodOut, uint8_t *wCmOut, uint8_t *hCmOut,
                             char nameOut[16]);
void tb710fu_dp_set_hotplug_cb(Tb710fuDpHotplugCb cb, void *ctx);
bool tb710fu_dp_dpu_start(const Tb710fuDpTiming *mode, uint32_t iova, uint32_t stride);
bool tb710fu_dp_dpu_flip(uint32_t iova, uint32_t stride, bool solidBlack);
void tb710fu_dp_dpu_stop(void);
uint32_t tb710fu_dp_dpu_frame_count(void);
// The line being scanned out, counted from the start of the vertical sync; UINT32_MAX while stopped.
uint32_t tb710fu_dp_dpu_line(void);
bool tb710fu_dp_dpu_flush_pending(void);
uint32_t tb710fu_dp_max_pclk_khz(void);
bool tb710fu_dp_set_sink_power(bool on);

// The QMP PHY that USB3 and DisplayPort share (Tb710fuUsb3Phy.h).
// Available once the USB role worker has settled in host mode, which is when the rail can be voted.
bool tb710fu_qmp_dp_available(void);
// Powers the PHY and gives DisplayPort 4 or 2 lanes; 2 while USB3 is running. 0 on failure.
unsigned tb710fu_qmp_dp_acquire(bool fourLane, bool reverse);
void tb710fu_qmp_dp_release(void);
}
