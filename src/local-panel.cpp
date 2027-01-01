/**
 * @file local-panel.cpp
 * @author Curt Henrichs
 * @brief LocalPanel - joins WiFi in the background and opens a setup network when needed
 * @version 0.1
 * @date 2026-12-30
 * @copyright Copyright (c) 2026
 * 
 * Carries out what local-panel-logic decides.
 */

//==============================================================================
//  Libraries
//==============================================================================

#include <Arduino.h>
#include <ESP8266WiFi.h>
#include <ESP8266mDNS.h>
#include <new>

#include "./local-panel.hpp"
#include "./local-panel-web.hpp"

//==============================================================================
//  Preprocessor Constants
//==============================================================================

#define HTTP_PORT                       (80)
#define NEW_NETWORK_DELAY               (500UL)     // ms
#define TIME_SERVER                     "pool.ntp.org"
#define FIRST_VALID_TIME                (1767225600L)   // 2026, the clock starts in 1970
#define MAX_NAME_LENGTH                 (27)    // Leaves room for "-a1b2" in 32 characters
#define AP_RETRY_TIME                   (10000UL)   // After the setup network could not be opened (ms)
#define RESULT_TIME                     (600000UL)  // How long the problem with a new network is shown (ms)

//==============================================================================
//  Private Module Variables
//==============================================================================

static ESP8266WebServer _server(HTTP_PORT);
static WiFiEventHandler _gotIpHandler;
static WiFiEventHandler _disconnectedHandler;
static volatile bool _gotIp = false;    // Since the start of the current try
static volatile int _failReason = 0;    // Last failure (WiFiDisconnectReason), 0 if none

//==============================================================================
//  Private Function Prototypes
//==============================================================================

static void _makeId(local_panel_t* panel);
static void _startTry(const char* ssid, const char* password);
static String _describeFailure(int reason, const char* ssid);
static void _openAp(local_panel_t* panel, unsigned long now);
static void _useSettings(local_panel_t* panel);
static const char* _timezoneRule(local_panel_t* panel);
static void _startLocalName(local_panel_t* panel);

//==============================================================================
//  Public Function Implementation
//==============================================================================

void local_panel_begin(local_panel_t* panel, unsigned long now) {
    // Start over in place, a copy would need a quarter of the stack
    typedef local_panel_t::_local_panel_state state_t;
    panel->state.~state_t();
    new (&panel->state) state_t();
    local_panel_settings_load(&panel->state.settings);
    local_panel_logic_begin(&panel->state.logic, now);
    _makeId(panel);
    _useSettings(panel);

    // Settings are kept by this library, not by the chip
    WiFi.persistent(false);
    WiFi.setAutoConnect(false);
    WiFi.setAutoReconnect(true); // Lets the chip repeat a failed attempt within one try

    _gotIp = false;
    _gotIpHandler = WiFi.onStationModeGotIP([](const WiFiEventStationModeGotIP&) {
        _gotIp = true;
    });
    _disconnectedHandler = WiFi.onStationModeDisconnected([](const WiFiEventStationModeDisconnected& event) {
        _gotIp = false;
        if (event.reason != WIFI_DISCONNECT_REASON_ASSOC_LEAVE) { // That is our own disconnect
            _failReason = event.reason;
        }
    });

    WiFi.mode(WIFI_STA);
    WiFi.hostname(panel->state.id);

    local_panel_web_begin(panel);
    local_panel_dashboard_begin(panel);
}

void local_panel_update(local_panel_t* panel, unsigned long now) {
    auto& state = panel->state;

    local_panel_inputs_t in;
    in.connected = _gotIp && WiFi.status() == WL_CONNECTED;
    in.hasNetwork = state.settings.ssid[0] != '\0';
    // Joining it ends the current connection, so let the answer to the browser out first
    in.newNetwork = state.newNetwork && (millis() - state.newNetworkTime) >= NEW_NETWORK_DELAY;
    in.pageUsed = state.pageUsed;
    state.newNetwork = state.newNetwork && !in.newNetwork;
    state.pageUsed = false;

    const bool wasConnected = (state.logic.mode == LOCAL_PANEL_CONNECTED);
    const local_panel_actions_t actions = local_panel_logic_step(&state.logic, &in, now);

    if (actions.stopTry) {
        WiFi.disconnect();
    }
    if (actions.dropNew) {
        state.newResult = _describeFailure(_failReason, state.newSsid);
        state.newResultTime = now;
    } else if (state.newResult.length() > 0 && (now - state.newResultTime) >= RESULT_TIME) {
        state.newResult = "";
    }
    if (actions.saveNew) {
        strlcpy(state.settings.ssid, state.newSsid, sizeof(state.settings.ssid));
        strlcpy(state.settings.wifiPassword, state.newPassword, sizeof(state.settings.wifiPassword));
        if (!local_panel_settings_save(&state.settings)) {
            state.newResult = String(state.newSsid) + " works, but could not be saved";
            state.newResultTime = now;
        }
    }
    if (actions.startSaved) {
        _startTry(state.settings.ssid, state.settings.wifiPassword);
    }
    if (actions.startNew) {
        _startTry(state.newSsid, state.newPassword);
    }
    if (actions.openAp || (state.logic.apOpen && !state.apUp && (now - state.apTime) >= AP_RETRY_TIME)) {
        _openAp(panel, now);
    }
    if (actions.closeAp) {
        WiFi.softAPdisconnect(true);
        WiFi.mode(WIFI_STA);
        state.apUp = false;
    }

    if (!wasConnected && state.logic.mode == LOCAL_PANEL_CONNECTED) {
        _startLocalName(panel);
        configTime(_timezoneRule(panel), TIME_SERVER); // Runs in the background, repeats every hour
        if (panel->hooks.connectedCb != NULL) {
            panel->hooks.connectedCb(panel);
        }
    }
    if (state.logic.mode == LOCAL_PANEL_CONNECTED) {
        MDNS.update();
    }

    local_panel_web_update(panel);
}

bool local_panel_is_connected(local_panel_t* panel) {
    return panel->state.logic.mode == LOCAL_PANEL_CONNECTED;
}

bool local_panel_server_enabled(local_panel_t* panel) {
    return panel->state.settings.serverEnabled;
}

const char* local_panel_server_url(local_panel_t* panel) {
    return panel->state.serverUrl;
}

const char* local_panel_serial(local_panel_t* panel) {
    return panel->state.serial;
}

const char* local_panel_key(local_panel_t* panel) {
    return panel->state.key;
}

bool local_panel_local_time(struct tm* local) {
    const time_t now = time(NULL);
    if (now < FIRST_VALID_TIME) {
        return false;
    }
    localtime_r(&now, local);
    return true;
}

const char* local_panel_id(local_panel_t* panel) {
    return panel->state.id;
}

void local_panel_reset(local_panel_t* panel) {
    (void)panel; // Settings and WiFi exist only once
    local_panel_settings_erase();
    ESP.restart();
}

ESP8266WebServer* local_panel_web_server(local_panel_t* panel) {
    (void)panel;
    return &_server;
}

bool local_panel_change_settings(local_panel_t* panel, const local_panel_settings_t* settings) {
    if (!local_panel_settings_save(settings)) {
        return false;
    }

    const String oldUrl = local_panel_server_url(panel);
    const bool wasEnabled = local_panel_server_enabled(panel);
    const String oldSerial = local_panel_serial(panel);
    const String oldKey = local_panel_key(panel);
    panel->state.settings = *settings;
    _useSettings(panel);
    if (panel->hooks.serverChangedCb != NULL
            && (oldUrl != local_panel_server_url(panel) || wasEnabled != local_panel_server_enabled(panel)
                || oldSerial != local_panel_serial(panel) || oldKey != local_panel_key(panel))) {
        panel->hooks.serverChangedCb(panel);
    }
    return true;
}

void local_panel_try_network(local_panel_t* panel, const char* ssid, const char* password) {
    strlcpy(panel->state.newSsid, ssid, sizeof(panel->state.newSsid));
    strlcpy(panel->state.newPassword, password, sizeof(panel->state.newPassword));
    panel->state.newResult = "";
    panel->state.newNetwork = true;
    panel->state.newNetworkTime = millis();
}

const char* local_panel_status_text(local_panel_t* panel) {
    auto& state = panel->state;

    state.statusText = state.newResult;
    if (state.newResult.length() > 0) {
        state.statusText += ". ";
    }

    if (state.newNetwork || state.logic.mode == LOCAL_PANEL_TRY_NEW) {
        state.statusText += String("Trying ") + state.newSsid;
    } else if (state.logic.mode == LOCAL_PANEL_TRY_SAVED) {
        state.statusText += String("Trying ") + state.settings.ssid;
    } else if (state.logic.mode == LOCAL_PANEL_CONNECTED) {
        state.statusText += String("Connected to ") + state.settings.ssid;
    } else {
        state.statusText += "Not connected";
    }

    return state.statusText.c_str();
}

//==============================================================================
//  Private Function Implementation
//==============================================================================

//! The id is also the host name, so only letters, digits and hyphens are allowed
static void _makeId(local_panel_t* panel) {
    char name[MAX_NAME_LENGTH + 1];
    strlcpy(name, (panel->name != NULL) ? panel->name : "", sizeof(name));
    for (char* c = name; *c != '\0'; c++) {
        if (!isalnum((unsigned char)*c)) {
            *c = '-';
        }
    }
    snprintf(panel->state.id, sizeof(panel->state.id), "%s-%04x", name, (unsigned int)(ESP.getChipId() & 0xFFFF));
}

static void _startTry(const char* ssid, const char* password) {
    // Leave the old network first, so that its connection does not count for the new one
    WiFi.disconnect();
    _gotIp = false;
    _failReason = 0;
    WiFi.begin(ssid, password);
}

static String _describeFailure(int reason, const char* ssid) {
    switch (reason) {
        case WIFI_DISCONNECT_REASON_NO_AP_FOUND:
            return String(ssid) + " was not found";

        // Routers report a wrong password in different ways, and these can have other causes too
        case WIFI_DISCONNECT_REASON_AUTH_EXPIRE:
        case WIFI_DISCONNECT_REASON_4WAY_HANDSHAKE_TIMEOUT:
        case WIFI_DISCONNECT_REASON_AUTH_FAIL:
        case WIFI_DISCONNECT_REASON_HANDSHAKE_TIMEOUT:
            return String(ssid) + " did not let the device in, check the password";

        default:
            return String("Could not join ") + ssid;
    }
}

static void _openAp(local_panel_t* panel, unsigned long now) {
    panel->state.apTime = now;
    panel->state.apUp = WiFi.mode(WIFI_AP_STA) && WiFi.softAP(panel->state.id, panel->state.settings.setupPassword);
}

//! Takes the defaults of the sketch for everything that is not set
static void _useSettings(local_panel_t* panel) {
    auto& state = panel->state;
    const local_panel_settings_t& s = state.settings;
    strlcpy(state.serverUrl, (s.serverUrl[0] != '\0') ? s.serverUrl : panel->defaultServerUrl, sizeof(state.serverUrl));
    strlcpy(state.serial, (s.serial[0] != '\0') ? s.serial : panel->defaultSerial, sizeof(state.serial));
    strlcpy(state.key, (s.key[0] != '\0') ? s.key : panel->defaultKey, sizeof(state.key));
    setTZ(_timezoneRule(panel));
}

static const char* _timezoneRule(local_panel_t* panel) {
    const char* timezone = panel->state.settings.timezone;
    return (timezone[0] != '\0') ? timezone : panel->defaultTimezone;
}

//! Makes the device reachable as <id>.local
static void _startLocalName(local_panel_t* panel) {
    MDNS.end();
    MDNS.begin(panel->state.id);
    MDNS.addService("http", "tcp", HTTP_PORT);
}
