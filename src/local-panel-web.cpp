/**
 * @file local-panel-web.cpp
 * @author Curt Henrichs
 * @brief Settings page of LocalPanel
 * @version 0.1
 * @date 2026-12-30
 * @copyright Copyright (c) 2026
 * 
 * The page works without JavaScript, because setup windows on phones can be limited.
 */

//==============================================================================
//  Libraries
//==============================================================================

#include <Arduino.h>
#include <DNSServer.h>
#include <ESP8266WiFi.h>
#include <Ticker.h>
#include <memory>

extern "C" {
#include <user_interface.h>
}

#include "./local-panel-web.hpp"

//==============================================================================
//  Preprocessor Constants
//==============================================================================

#define SETTINGS_PATH                   LOCAL_PANEL_SETTINGS_PATH
#define SEARCH_PATH                     "/settings/search"
#define DNS_PORT                        (53)
#define MAX_NETWORKS                    (20)

//==============================================================================
//  Data Structure Declaration
//==============================================================================

typedef enum _search {
    SEARCH_NONE,
    SEARCH_WANTED,              //! Starts when no network is being tried
    SEARCH_RUNNING
} _search_t;

//==============================================================================
//  Private Module Variables
//==============================================================================

static const char PAGE_START[] PROGMEM = R"(<!DOCTYPE html><html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1"><style>
body{font:16px sans-serif;max-width:26em;margin:1em auto;padding:0 1em;color:#222;background:#fff}
label{display:block;margin:1em 0 .2em}input,select,button{font:inherit;padding:.5em;box-sizing:border-box}
input[type=text],input[type=password],select{width:100%}button{margin-top:1em}
h2{font-size:1.1em;margin:1.8em 0 0}.box{padding:.7em;border-radius:.3em;background:#eee}
button.on{background:#1a6;color:#fff}.error{background:#fbd5d5}.warn{background:#fdeeba}small{color:#555}</style>
)";

static local_panel_t* _panel = NULL;
static DNSServer _dns;
static bool _dnsRunning = false;
static String _formCode;                // Proves that a form comes from our own page
static String _message;                 // Shown once, on the next page
static _search_t _search = SEARCH_NONE;
static bool _searchAsked = false;       // By the owner, not by the device itself
static bool _searchDisturbed = false;   // A try to join began meanwhile
static Ticker _requestTimer;
static volatile bool _inRequest = false;
static volatile unsigned long _requestStart = 0;    // ms
static String _networks[MAX_NETWORKS];  // Strongest first
static int _numNetworks = 0;

//==============================================================================
//  Private Function Prototypes
//==============================================================================

static void _checkRequest();
static void _updateDns();
static void _updateSearch();
static void _handleOther();
static void _handlePage();
static void _handleSave();
static void _handleSearch();
static void _sendPage(int code, const String& error);
static String _option(const String& ssid, bool selected);

//==============================================================================
//  Public Function Implementation
//==============================================================================

void local_panel_web_begin(local_panel_t* panel) {
    ESP8266WebServer* server = local_panel_web_server(panel);
    const bool firstTime = (_panel == NULL);
    _panel = panel;
    _message = "";
    _search = SEARCH_NONE;
    _numNetworks = 0;

    _formCode = "";
    for (int i = 0; i < 4; i++) {
        char part[9];
        snprintf(part, sizeof(part), "%08x", (unsigned int)ESP.random());
        _formCode += part;
    }

    if (firstTime) {
        server->on(SETTINGS_PATH, HTTP_GET, _handlePage);
        server->on(SETTINGS_PATH, HTTP_POST, _handleSave);
        server->on(SEARCH_PATH, HTTP_POST, _handleSearch);
        server->onNotFound(_handleOther);
        server->begin();
        _requestTimer.attach_ms(1000, _checkRequest);
    }
}

void local_panel_web_update(local_panel_t* panel) {
    _updateDns();
    _updateSearch();

    _requestStart = millis();
    _inRequest = true;
    local_panel_web_server(panel)->handleClient();
    _inRequest = false;
}

String local_panel_escape_html(const String& text) {
    String safe;
    safe.reserve(text.length());
    for (char c : text) {
        switch (c) {
            case '&':  safe += F("&amp;");  break;
            case '<':  safe += F("&lt;");   break;
            case '>':  safe += F("&gt;");   break;
            case '"':  safe += F("&quot;"); break;
            case '\'': safe += F("&#39;");  break;
            default:   safe += c;
        }
    }
    return safe;
}

bool local_panel_is_setup_client(const IPAddress& local, const IPAddress& remote, const IPAddress& ap, 
        const IPAddress& station, const IPAddress& stationMask) {
    const uint32_t apMask = IPAddress(255, 255, 255, 0).v4();
    const bool fromSetup = (remote.v4() & apMask) == (ap.v4() & apMask);
    // If the home network uses the same addresses, nobody can tell. Ask for the login then
    const bool fromHome = station.v4() != 0 
        && (remote.v4() & stationMask.v4()) == (station.v4() & stationMask.v4());
    return local == ap && fromSetup && !fromHome;
}

//==============================================================================
//  Private Function Implementation - Background
//==============================================================================

//! The web server of the core can wait forever for the rest of a broken request, and nothing else
//! runs meanwhile. Called by a timer, so it still works then
static void _checkRequest() {
    if (_inRequest && (millis() - _requestStart) >= LOCAL_PANEL_REQUEST_TIMEOUT) {
        system_restart();
    }
}

//! While the setup network is open, every name leads to the device. That makes phones open the page
static void _updateDns() {
    const bool apOpen = _panel->state.apUp;
    if (apOpen && !_dnsRunning) {
        _dns.start(DNS_PORT, "*", WiFi.softAPIP());
        _search = SEARCH_WANTED; // So that the list is ready when the page opens
        _searchAsked = false;
    } else if (!apOpen && _dnsRunning) {
        _dns.stop();
    }
    _dnsRunning = apOpen;

    if (_dnsRunning) {
        _dns.processNextRequest();
    }
}

static void _updateSearch() {
    // The chip cannot search and join at the same time
    const local_panel_mode_t mode = _panel->state.logic.mode;
    const bool joining = mode == LOCAL_PANEL_TRY_SAVED || mode == LOCAL_PANEL_TRY_NEW || _panel->state.newNetwork;

    if (_search == SEARCH_NONE) {
        return;
    } else if (_search == SEARCH_WANTED) {
        if (!joining) {
            WiFi.scanNetworks(true);
            _search = SEARCH_RUNNING;
            _searchDisturbed = false;
        }
        return;
    }

    _searchDisturbed = _searchDisturbed || joining;
    const int found = WiFi.scanComplete();
    if (found == WIFI_SCAN_RUNNING) {
        return;
    } else if (found < 0 || _searchDisturbed) { // Then the chip reports no networks at all
        WiFi.scanDelete();
        _search = SEARCH_WANTED;
        return;
    }

    // Take the strongest one that is not in the list yet, until none is left
    _numNetworks = 0;
    while (_numNetworks < MAX_NETWORKS) {
        int best = -1;
        for (int i = 0; i < found; i++) {
            bool known = WiFi.SSID(i).length() == 0; // Hidden networks have no name
            for (int j = 0; j < _numNetworks; j++) {
                known = known || _networks[j] == WiFi.SSID(i);
            }
            if (!known && (best < 0 || WiFi.RSSI(i) > WiFi.RSSI(best))) {
                best = i;
            }
        }
        if (best < 0) {
            break;
        }
        _networks[_numNetworks++] = WiFi.SSID(best);
    }
    WiFi.scanDelete();
    _search = SEARCH_NONE;
}

//==============================================================================
//  Private Function Implementation - Requests
//==============================================================================

bool local_panel_web_on_setup_network() {
    WiFiClient& client = local_panel_web_server(_panel)->client();
    return _panel->state.apUp && local_panel_is_setup_client(client.localIP(), client.remoteIP(), 
        WiFi.softAPIP(), WiFi.localIP(), WiFi.subnetMask());
}

//! Asks for the login if needed. Answers the request itself if it returns false
bool local_panel_web_is_allowed() {
    ESP8266WebServer* server = local_panel_web_server(_panel);
    if (local_panel_web_on_setup_network() || server->authenticate(LOCAL_PANEL_LOGIN_USER, _panel->state.settings.setupPassword)) {
        return true;
    }
    server->requestAuthentication(DIGEST_AUTH, _panel->state.id, F("Please log in"));
    return false;
}

//! Another website could send a form through the owner's browser, but it cannot know the code
bool local_panel_web_has_form_code() {
    ESP8266WebServer* server = local_panel_web_server(_panel);
    if (server->arg("code") == _formCode) {
        return true;
    }
    server->send(403, F("text/plain"), F("This page is out of date. Go back, reload it and try again."));
    return false;
}

void local_panel_web_redirect(const String& location) {
    ESP8266WebServer* server = local_panel_web_server(_panel);
    server->sendHeader(F("Location"), location);
    // 303 makes the browser load the page after a form, instead of sending the form again
    server->send(server->method() == HTTP_POST ? 303 : 302, F("text/plain"), "");
}

void local_panel_web_open_settings() {
    const bool onSetup = local_panel_web_on_setup_network();
    local_panel_web_redirect(onSetup ? String("http://") + WiFi.softAPIP().toString() + SETTINGS_PATH : String(SETTINGS_PATH));
}

static void _handleOther() {
    ESP8266WebServer* server = local_panel_web_server(_panel);
    if (local_panel_web_on_setup_network()) {
        local_panel_web_open_settings();
    } else {
        server->send(404, F("text/plain"), F("Not found"));
    }
}

static void _handlePage() {
    if (local_panel_web_is_allowed()) {
        _panel->state.pageUsed = true;
        _sendPage(200, "");
    }
}

static void _handleSearch() {
    if (local_panel_web_is_allowed() && local_panel_web_has_form_code()) {
        _panel->state.pageUsed = true;
        if (_search == SEARCH_NONE) {
            _search = SEARCH_WANTED;
        }
        _searchAsked = true;
        local_panel_web_redirect(SETTINGS_PATH);
    }
}

//! Checks everything first, so that either all or nothing is saved
static void _handleSave() {
    if (!local_panel_web_is_allowed() || !local_panel_web_has_form_code()) {
        return;
    }
    _panel->state.pageUsed = true;

    ESP8266WebServer* server = local_panel_web_server(_panel);
    std::unique_ptr<local_panel_settings_t> copy(new local_panel_settings_t(_panel->state.settings)); // Too big for the stack
    local_panel_settings_t& settings = *copy;
    const char* error = NULL;

    // Server. An empty address, or the default itself, follows the default of the sketch
    settings.serverEnabled = server->hasArg("useServer");
    String url = server->arg("serverUrl");
    url.trim();
    if (url.length() == 0) {
        settings.serverUrl[0] = '\0';
    } else {
        error = local_panel_check_url(url.c_str(), settings.serverUrl, sizeof(settings.serverUrl));
        if (error == NULL && strcmp(settings.serverUrl, _panel->defaultServerUrl) == 0) {
            settings.serverUrl[0] = '\0';
        }
    }

    // Serial number, key and time zone. The first and last can be the default, an empty key keeps the old one
    String serial = server->arg("serial");
    serial.trim();
    if (error == NULL && server->hasArg("serial")) {
        const bool isDefault = serial.length() == 0 || serial == _panel->defaultSerial;
        error = isDefault ? NULL : local_panel_check_serial(serial.c_str());
        strlcpy(settings.serial, isDefault ? "" : serial.c_str(), sizeof(settings.serial));
    }
    String key = server->arg("key");
    key.trim();
    if (error == NULL && key.length() > 0) {
        error = local_panel_check_key(key.c_str());
        strlcpy(settings.key, key.c_str(), sizeof(settings.key));
    }
    const String timezone = server->arg("timezone");
    if (error == NULL && server->hasArg("timezone")) {
        error = local_panel_check_timezone(timezone.c_str());
        strlcpy(settings.timezone, (timezone == _panel->defaultTimezone) ? "" : timezone.c_str(), sizeof(settings.timezone));
    }

    // Setup password, empty keeps the old one
    const String setupPassword = server->arg("setupPassword");
    if (error == NULL && setupPassword.length() > 0) {
        error = local_panel_check_setup_password(setupPassword.c_str());
        strlcpy(settings.setupPassword, setupPassword.c_str(), sizeof(settings.setupPassword));
    }

    // Network. An empty password keeps the old one if the network stays the same
    const String otherSsid = server->arg("otherSsid");
    const String ssid = (otherSsid.length() > 0) ? otherSsid : server->arg("ssid");
    const String wifiPassword = server->arg("wifiPassword");
    const bool tryNetwork = ssid.length() > 0 && (wifiPassword.length() > 0 || ssid != settings.ssid);
    if (error == NULL && ssid.length() == 0 && wifiPassword.length() > 0) {
        error = "Please choose the network that this WiFi password is for";
    }
    if (error == NULL && tryNetwork) {
        error = local_panel_check_ssid(ssid.c_str());
    }
    if (error == NULL && tryNetwork) {
        error = local_panel_check_wifi_password(wifiPassword.c_str());
    }

    if (error != NULL) {
        _sendPage(400, error);
        return;
    }

    if (!local_panel_change_settings(_panel, &settings)) {
        _message = F("Saving failed, please try again.");
    } else if (!tryNetwork) {
        _message = F("Saved.");
    } else { // The network is only saved once it works, the status tells how that goes
        local_panel_try_network(_panel, ssid.c_str(), wifiPassword.c_str());
    }
    local_panel_web_redirect(SETTINGS_PATH);
}

//==============================================================================
//  Private Function Implementation - Page
//==============================================================================

static void _sendPage(int code, const String& error) {
    ESP8266WebServer* server = local_panel_web_server(_panel);
    const auto& state = _panel->state;
    const bool tryingNew = state.newNetwork || state.logic.mode == LOCAL_PANEL_TRY_NEW;
    const bool searching = _search != SEARCH_NONE;
    const String id = local_panel_escape_html(state.id);

    String head;
    // Reloading deletes what is typed, so only when the owner just asked for something
    if ((tryingNew || (searching && _searchAsked)) && error.length() == 0) {
        head = F("<meta http-equiv=\"refresh\" content=\"3;url=" SETTINGS_PATH "\">");
    }
    String page = local_panel_web_page_start(head);
    page.reserve(6500);
    if (_panel->numControls > 0) {
        page += F("<p><a href=\"/\">Controls</a></p>");
    }

    // Status and messages
    if (error.length() > 0) {
        page += "<p class=\"box error\">" + local_panel_escape_html(error) + ". Nothing was saved.</p>";
    } else if (_message.length() > 0) {
        page += "<p class=\"box\">" + local_panel_escape_html(_message) + "</p>";
        _message = "";
    }
    page += "<p class=\"box\">" + local_panel_escape_html(local_panel_status_text(_panel));
    if (local_panel_is_connected(_panel)) {
        const String ip = WiFi.localIP().toString();
        page += "<br>On your home network, this page is at <a href=\"http://" + id + ".local" SETTINGS_PATH "\">http://" + id
            + ".local" SETTINGS_PATH "</a> or <a href=\"http://" + ip + SETTINGS_PATH "\">http://" + ip + SETTINGS_PATH
            + "</a>. User: " LOCAL_PANEL_LOGIN_USER;
    } else if (tryingNew) {
        page += F("<br>This takes up to 20 seconds. Your phone may leave this network for a moment.");
    }
    page += F("</p>");
    if (strcmp(state.settings.setupPassword, LOCAL_PANEL_DEFAULT_SETUP_PASSWORD) == 0) {
        page += F("<p class=\"box warn\">Set your own setup password below. Everyone can look up the one this device came with.</p>");
    }

    // Search has its own form, so that it does not save anything
    page += "<form method=\"post\" action=\"" SEARCH_PATH "\">" + local_panel_web_form_code_field();
    page += F("<button>Search for networks</button>");
    page += searching ? F(" Searching...</form>") : F("</form>");

    // Settings
    const String url = (error.length() > 0) ? server->arg("serverUrl") : String(local_panel_server_url(_panel));
    const bool useServer = (error.length() > 0) ? server->hasArg("useServer") : state.settings.serverEnabled;
    page += "<form method=\"post\" action=\"" SETTINGS_PATH "\">" + local_panel_web_form_code_field();
    page += F("<h2>WiFi</h2><label for=\"s\">Network</label><select id=\"s\" name=\"ssid\">");
    const String chosen = (error.length() > 0) ? server->arg("ssid") : String(state.settings.ssid);
    if (chosen.length() > 0) {
        page += _option(chosen, true);
    } else {
        page += F("<option value=\"\">Please choose</option>");
    }
    if (state.settings.ssid[0] != '\0' && chosen != state.settings.ssid) {
        page += _option(state.settings.ssid, false);
    }
    for (int i = 0; i < _numNetworks; i++) {
        if (_networks[i] != state.settings.ssid && _networks[i] != chosen) {
            page += _option(_networks[i], false);
        }
    }
    page += F("</select><label for=\"o\">Or type a name, for hidden networks</label><input type=\"text\" id=\"o\" name=\"otherSsid\" value=\"");
    page += (error.length() > 0) ? local_panel_escape_html(server->arg("otherSsid")) : String();
    page += F("\"><label for=\"w\">WiFi password</label><input type=\"password\" id=\"w\" name=\"wifiPassword\" autocomplete=\"off\">"
        "<small>Leave empty to keep the network as it is, or for an open network.</small>"
        "<h2>Server</h2><label><input type=\"checkbox\" name=\"useServer\"");
    page += useServer ? F(" checked") : F("");
    page += F("> Use a server</label><label for=\"u\">Address</label><input type=\"text\" id=\"u\" name=\"serverUrl\" value=\"");
    page += local_panel_escape_html(url);
    page += F("\"><label for=\"n\">Serial number</label><input type=\"text\" id=\"n\" name=\"serial\" value=\"");
    page += local_panel_escape_html((error.length() > 0) ? server->arg("serial") : String(local_panel_serial(_panel)));
    page += F("\"><label for=\"k\">New key</label><input type=\"password\" id=\"k\" name=\"key\" autocomplete=\"off\"><small>");
    page += (state.settings.key[0] != '\0') ? F("A key is saved.") : F("The default key is in use.");
    page += F(" Leave empty to keep it.</small><h2>Time zone</h2><select name=\"timezone\" aria-label=\"Time zone\">");
    const String timezone = (error.length() > 0 && server->hasArg("timezone")) ? server->arg("timezone") 
        : String(state.settings.timezone[0] != '\0' ? state.settings.timezone : _panel->defaultTimezone);
    for (int i = 0; i < LOCAL_PANEL_NUM_TIMEZONES; i++) {
        page += String("<option value=\"") + LOCAL_PANEL_TIMEZONES[i].rule + "\"" 
            + (timezone == LOCAL_PANEL_TIMEZONES[i].rule ? " selected>" : ">") + LOCAL_PANEL_TIMEZONES[i].name + "</option>";
    }
    page += F("</select><h2>Setup password</h2><label for=\"p\">New password</label>"
        "<input type=\"password\" id=\"p\" name=\"setupPassword\" autocomplete=\"new-password\">"
        "<small>For this page and the setup network. Leave empty to keep it.</small><br><button>Save</button></form></body></html>");

    local_panel_web_send_page(code, page);
}

String local_panel_web_form_code_field() {
    return "<input type=\"hidden\" name=\"code\" value=\"" + _formCode + "\">";
}

String local_panel_web_page_start(const String& head) {
    const String id = local_panel_escape_html(_panel->state.id);
    return String(FPSTR(PAGE_START)) + head + "<title>" + id + "</title></head><body><h1>" + id + "</h1>";
}

void local_panel_web_send_page(int code, const String& page) {
    ESP8266WebServer* server = local_panel_web_server(_panel);
    server->sendHeader(F("Cache-Control"), F("no-store"));
    server->sendHeader(F("X-Frame-Options"), F("DENY"));
    server->send(code, F("text/html"), page);
}

static String _option(const String& ssid, bool selected) {
    const String safe = local_panel_escape_html(ssid);
    return "<option value=\"" + safe + "\"" + (selected ? " selected" : "") + ">" + safe + "</option>";
}
