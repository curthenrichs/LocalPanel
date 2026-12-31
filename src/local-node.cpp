/**
 * @file local-node.cpp
 * @author Curt Henrichs
 * @brief Local Node - joins WiFi in the background and opens a setup network when needed
 * @version 0.1
 * @date 2026-12-30
 * @copyright Copyright (c) 2026
 * 
 * Carries out what local-node-logic decides.
 */

//==============================================================================
//  Libraries
//==============================================================================

#include <Arduino.h>
#include <ESP8266WiFi.h>
#include <ESP8266mDNS.h>
#include <new>

#include "./local-node.hpp"
#include "./local-node-web.hpp"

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

static void _makeId(local_node_t* node);
static void _startTry(const char* ssid, const char* password);
static String _describeFailure(int reason, const char* ssid);
static void _openAp(local_node_t* node, unsigned long now);
static void _useSettings(local_node_t* node);
static const char* _timezoneRule(local_node_t* node);
static void _startLocalName(local_node_t* node);

//==============================================================================
//  Public Function Implementation
//==============================================================================

void local_node_begin(local_node_t* node, unsigned long now) {
    // Start over in place, a copy would need a quarter of the stack
    typedef local_node_t::_local_node_state state_t;
    node->state.~state_t();
    new (&node->state) state_t();
    local_node_settings_load(&node->state.settings);
    local_node_logic_begin(&node->state.logic, now);
    _makeId(node);
    _useSettings(node);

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
    WiFi.hostname(node->state.id);

    local_node_web_begin(node);
    local_node_dashboard_begin(node);
}

void local_node_update(local_node_t* node, unsigned long now) {
    auto& state = node->state;

    local_node_inputs_t in;
    in.connected = _gotIp && WiFi.status() == WL_CONNECTED;
    in.hasNetwork = state.settings.ssid[0] != '\0';
    // Joining it ends the current connection, so let the answer to the browser out first
    in.newNetwork = state.newNetwork && (millis() - state.newNetworkTime) >= NEW_NETWORK_DELAY;
    in.pageUsed = state.pageUsed;
    state.newNetwork = state.newNetwork && !in.newNetwork;
    state.pageUsed = false;

    const bool wasConnected = (state.logic.mode == LOCAL_NODE_CONNECTED);
    const local_node_actions_t actions = local_node_logic_step(&state.logic, &in, now);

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
        if (!local_node_settings_save(&state.settings)) {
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
        _openAp(node, now);
    }
    if (actions.closeAp) {
        WiFi.softAPdisconnect(true);
        WiFi.mode(WIFI_STA);
        state.apUp = false;
    }

    if (!wasConnected && state.logic.mode == LOCAL_NODE_CONNECTED) {
        _startLocalName(node);
        configTime(_timezoneRule(node), TIME_SERVER); // Runs in the background, repeats every hour
        if (node->hooks.connectedCb != NULL) {
            node->hooks.connectedCb(node);
        }
    }
    if (state.logic.mode == LOCAL_NODE_CONNECTED) {
        MDNS.update();
    }

    local_node_web_update(node);
}

bool local_node_is_connected(local_node_t* node) {
    return node->state.logic.mode == LOCAL_NODE_CONNECTED;
}

bool local_node_server_enabled(local_node_t* node) {
    return node->state.settings.serverEnabled;
}

const char* local_node_server_url(local_node_t* node) {
    return node->state.serverUrl;
}

const char* local_node_serial(local_node_t* node) {
    return node->state.serial;
}

const char* local_node_key(local_node_t* node) {
    return node->state.key;
}

bool local_node_local_time(struct tm* local) {
    const time_t now = time(NULL);
    if (now < FIRST_VALID_TIME) {
        return false;
    }
    localtime_r(&now, local);
    return true;
}

const char* local_node_id(local_node_t* node) {
    return node->state.id;
}

void local_node_reset(local_node_t* node) {
    (void)node; // Settings and WiFi exist only once
    local_node_settings_erase();
    ESP.restart();
}

ESP8266WebServer* local_node_web_server(local_node_t* node) {
    (void)node;
    return &_server;
}

bool local_node_change_settings(local_node_t* node, const local_node_settings_t* settings) {
    if (!local_node_settings_save(settings)) {
        return false;
    }

    const String oldUrl = local_node_server_url(node);
    const bool wasEnabled = local_node_server_enabled(node);
    const String oldSerial = local_node_serial(node);
    const String oldKey = local_node_key(node);
    node->state.settings = *settings;
    _useSettings(node);
    if (node->hooks.serverChangedCb != NULL
            && (oldUrl != local_node_server_url(node) || wasEnabled != local_node_server_enabled(node)
                || oldSerial != local_node_serial(node) || oldKey != local_node_key(node))) {
        node->hooks.serverChangedCb(node);
    }
    return true;
}

void local_node_try_network(local_node_t* node, const char* ssid, const char* password) {
    strlcpy(node->state.newSsid, ssid, sizeof(node->state.newSsid));
    strlcpy(node->state.newPassword, password, sizeof(node->state.newPassword));
    node->state.newResult = "";
    node->state.newNetwork = true;
    node->state.newNetworkTime = millis();
}

const char* local_node_status_text(local_node_t* node) {
    auto& state = node->state;

    state.statusText = state.newResult;
    if (state.newResult.length() > 0) {
        state.statusText += ". ";
    }

    if (state.newNetwork || state.logic.mode == LOCAL_NODE_TRY_NEW) {
        state.statusText += String("Trying ") + state.newSsid;
    } else if (state.logic.mode == LOCAL_NODE_TRY_SAVED) {
        state.statusText += String("Trying ") + state.settings.ssid;
    } else if (state.logic.mode == LOCAL_NODE_CONNECTED) {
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
static void _makeId(local_node_t* node) {
    char name[MAX_NAME_LENGTH + 1];
    strlcpy(name, (node->name != NULL) ? node->name : "", sizeof(name));
    for (char* c = name; *c != '\0'; c++) {
        if (!isalnum((unsigned char)*c)) {
            *c = '-';
        }
    }
    snprintf(node->state.id, sizeof(node->state.id), "%s-%04x", name, (unsigned int)(ESP.getChipId() & 0xFFFF));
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

static void _openAp(local_node_t* node, unsigned long now) {
    node->state.apTime = now;
    node->state.apUp = WiFi.mode(WIFI_AP_STA) && WiFi.softAP(node->state.id, node->state.settings.setupPassword);
}

//! Takes the defaults of the sketch for everything that is not set
static void _useSettings(local_node_t* node) {
    auto& state = node->state;
    const local_node_settings_t& s = state.settings;
    strlcpy(state.serverUrl, (s.serverUrl[0] != '\0') ? s.serverUrl : node->defaultServerUrl, sizeof(state.serverUrl));
    strlcpy(state.serial, (s.serial[0] != '\0') ? s.serial : node->defaultSerial, sizeof(state.serial));
    strlcpy(state.key, (s.key[0] != '\0') ? s.key : node->defaultKey, sizeof(state.key));
    setTZ(_timezoneRule(node));
}

static const char* _timezoneRule(local_node_t* node) {
    const char* timezone = node->state.settings.timezone;
    return (timezone[0] != '\0') ? timezone : node->defaultTimezone;
}

//! Makes the device reachable as <id>.local
static void _startLocalName(local_node_t* node) {
    MDNS.end();
    MDNS.begin(node->state.id);
    MDNS.addService("http", "tcp", HTTP_PORT);
}
