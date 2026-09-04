#pragma once

// ============================================================
//  Wi-Fi
// ============================================================
#define WIFI_SSID         "your-ssid"
#define WIFI_PASSWORD     "your-password"
#define WIFI_CONNECT_TIMEOUT_MS 10000UL

// If STA connect fails within the timeout above, fall back to a local AP
// so the device is still reachable to fix Wi-Fi settings.
#define WIFI_AP_FALLBACK   true
#define WIFI_AP_SSID       "DLD640-Setup"
#define WIFI_AP_PASSWORD   "dld640setup"   // must be 8+ chars for WPA2

// ============================================================
//  UART / Dali protocol
// ============================================================
// Matches the core's factory default. Never expose changing this at
// runtime from the web UI -- see web_server.cpp routes_comm handling.
#define DALI_UART_BAUD 38400

// Minimum spacing enforced between ANY two outgoing frames -- telemetry
// polls, key presses, macros, and manual console commands all share this
// floor. This is the actual fix for the polling-rate problem: the earlier
// version only paced the telemetry timer and let key presses / macros
// jump the queue, so frames could still land back-to-back faster than the
// core could digest them. Now every send goes through the same queue.
#define DALI_MIN_COMMAND_SPACING_MS 250UL

// How often the telemetry poller enqueues its round-robin status
// requests (GTV / QYA / QYI / QYM). The core's actual command turnaround
// time isn't documented anywhere (not in the D8X3C manual, not on the
// RECESSIM wiki) -- 1000ms is a conservative starting point, not a
// measured value. Tune this against real hardware: if responses start
// arriving late or out of order, raise it; if telemetry feels sluggish
// and the core keeps up fine, lower it. Only this constant should need
// to change -- DALI_MIN_COMMAND_SPACING_MS above still protects against
// a too-low value here flooding the link.
#define TELEMETRY_POLL_INTERVAL_MS 1000UL

// Size of the outgoing UART command queue (fixed, no heap allocation).
#define UART_QUEUE_DEPTH 8

// ============================================================
//  Status OLED
// ============================================================
// How often the display redraws. Independent of TELEMETRY_POLL_INTERVAL_MS
// above -- the screen just re-renders whatever the latest snapshot is,
// it doesn't drive any new UART traffic itself.
#define DISPLAY_REFRESH_MS 500UL

// How old the last successful telemetry poll can be before the display's
// "OK"/"DOWN" header treats the link as down. No direct health signal
// exists for the UART link beyond telemetry succeeding, so this is a
// proxy, not a true link-layer check.
#define DISPLAY_LINK_STALE_MS (TELEMETRY_POLL_INTERVAL_MS * 3)

// ============================================================
//  Field sync (read-all-from-camera / push-all-to-camera jobs)
// ============================================================
// There's no per-command ack, timeout, or retry at the transport layer
// (see uart_core_link.cpp) -- responses self-identify by command name
// in the payload (e.g. "SCO,161"), so a job here just paces one request
// at a time and updates whatever comes back, without knowing for certain
// whether a given field's response was lost. FIELD_SYNC_STEP_MS paces
// that -- keep it >= DALI_MIN_COMMAND_SPACING_MS so this job can never
// flood the shared queue.
#define FIELD_SYNC_STEP_MS 150UL

// ============================================================
//  Web server
// ============================================================
#define HTTP_PORT 80

// ============================================================
//  Presets
// ============================================================
#define PRESET_DIR "/presets"
#define PRESET_NAME_MAX_LEN 32

// ============================================================
//  Debug console
// ============================================================
#define DEBUG_LOG_CAPACITY 40   // number of TX/RX lines kept for /debug
