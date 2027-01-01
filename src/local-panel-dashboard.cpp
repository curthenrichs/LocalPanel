/**
 * @file local-panel-dashboard.cpp
 * @author Curt Henrichs
 * @brief Page and API to control the device
 * @version 0.1
 * @date 2026-12-30
 * @copyright Copyright (c) 2026
 * 
 * The buttons work without JavaScript. With it, the page also follows changes from elsewhere.
 */

//==============================================================================
//  Libraries
//==============================================================================

#include <ESP8266WiFi.h>

#include "./local-panel.hpp"
#include "./local-panel-web.hpp"

//==============================================================================
//  Preprocessor Constants
//==============================================================================

#define API_PATH                        "/api/state"
#define API_HEADER                      "X-Local-Panel"  // Other websites cannot send this through a browser

//==============================================================================
//  Private Module Variables
//==============================================================================

static const char SCRIPT[] PROGMEM = R"(<script>
setInterval(async()=>{try{let s=(await(await fetch(')" API_PATH R"(')).json()).state;
document.querySelectorAll('[data-c]').forEach(e=>{let v=s[e.dataset.c];
if(e.tagName=='BUTTON')e.className=e.value==v?'on':'';else e.textContent=v})}catch(e){}},5000)
</script>)";

static local_panel_t* _panel = NULL;

//==============================================================================
//  Private Function Prototypes
//==============================================================================

static void _handlePage();
static void _handleButton();
static void _handleGet();
static void _handleSet();
static String _setAll(const char* ignoredArg);
static void _sendState();
static const local_panel_control_t* _findControl(const String& name);
static String _nextOption(const char** options);
static String _json(const String& text);

//==============================================================================
//  Public Function Implementation
//==============================================================================

void local_panel_dashboard_begin(local_panel_t* panel) {
    const bool firstTime = (_panel == NULL);
    _panel = panel;
    if (firstTime) {
        ESP8266WebServer* server = local_panel_web_server(panel);
        server->collectHeaders(API_HEADER);
        server->on("/", HTTP_GET, _handlePage);
        server->on("/", HTTP_POST, _handleButton);
        server->on(API_PATH, HTTP_GET, _handleGet);
        server->on(API_PATH, HTTP_POST, _handleSet);
    }
}

bool local_panel_control_accepts(const local_panel_control_t& control, const String& value) {
    const char* options = control.options;

    if (control.set == NULL || control.type == LOCAL_PANEL_TEXT) {
        return false;

    } else if (control.type == LOCAL_PANEL_CHOICE) {
        while (options != NULL) {
            if (_nextOption(&options) == value) {
                return true;
            }
        }
        return false;

    } else if (control.type == LOCAL_PANEL_TIME) {
        return value.length() == 5 && isdigit((unsigned char)value[0]) && isdigit((unsigned char)value[1]) 
            && value[2] == ':' && isdigit((unsigned char)value[3]) && isdigit((unsigned char)value[4])
            && value.substring(0, 2).toInt() < 24 && value.substring(3).toInt() < 60;

    } else if (control.type == LOCAL_PANEL_NUMBER) {
        bool digits = false;
        int dots = 0;
        for (size_t i = 0; i < value.length(); i++) {
            const char c = value[i];
            digits = digits || isdigit((unsigned char)c);
            dots += (c == '.');
            if (!isdigit((unsigned char)c) && c != '.' && !(c == '-' && i == 0)) {
                return false;
            }
        }
        const float lowest = _nextOption(&options).toFloat();
        const float highest = _nextOption(&options).toFloat();
        return digits && dots <= 1 && value.toFloat() >= lowest && value.toFloat() <= highest;
    }

    return true;
}

//==============================================================================
//  Private Function Implementation - Requests
//==============================================================================

static void _handlePage() {
    ESP8266WebServer* server = local_panel_web_server(_panel);
    // Phones look for the internet under other names, they get the settings
    const bool otherName = local_panel_web_on_setup_network() && server->hostHeader() != WiFi.softAPIP().toString();
    if (_panel->numControls == 0 || otherName) {
        local_panel_web_open_settings();
        return;
    } else if (!local_panel_web_is_allowed()) {
        return;
    }

    String page = local_panel_web_page_start("");
    page.reserve(5000);
    for (int i = 0; i < _panel->numControls; i++) {
        const local_panel_control_t& control = _panel->controls[i];
        const String value = (control.get != NULL) ? control.get() : String();
        const String name = String("\"") + control.name + "\"";
        const String label = local_panel_escape_html(control.label);

        page += "<form method=\"post\" action=\"/\">" + local_panel_web_form_code_field();
        if (control.type == LOCAL_PANEL_BUTTON) {
            page += "<button name=" + name + " value=\"1\">" + label + "</button>";
        } else if (control.type == LOCAL_PANEL_CHOICE) {
            page += "<h2>" + label + "</h2>";
            for (const char* options = control.options; options != NULL; ) {
                const String option = _nextOption(&options);
                const String safe = local_panel_escape_html(option);
                page += "<button name=" + name + " data-c=" + name + " value=\"" + safe + "\"" 
                    + (option == value ? " class=\"on\">" : ">") + safe + "</button> ";
            }
        } else {
            page += "<h2>" + label + ": <span data-c=" + name + ">" + local_panel_escape_html(value) + "</span></h2>";
            if (control.type == LOCAL_PANEL_NUMBER) {
                const char* options = control.options;
                const String lowest = _nextOption(&options);
                const String highest = _nextOption(&options);
                page += "<input type=\"number\" step=\"any\" required name=" + name + " aria-label=\"" + label + "\" min=\"" 
                    + lowest + "\" max=\"" + highest + "\"> <button>Set</button>";
            } else if (control.type == LOCAL_PANEL_TIME) {
                page += "<input type=\"time\" required name=" + name + " aria-label=\"" + label + "\"> <button>Set</button>";
            }
        }
        page += "</form>";
    }
    page += "<p><a href=\"" LOCAL_PANEL_SETTINGS_PATH "\">Settings</a></p>";
    page += FPSTR(SCRIPT);
    page += "</body></html>";
    local_panel_web_send_page(200, page);
}

//! A button on our own page
static void _handleButton() {
    if (!local_panel_web_is_allowed() || !local_panel_web_has_form_code()) {
        return;
    }
    const String error = _setAll("code");
    if (error.length() > 0) {
        local_panel_web_server(_panel)->send(400, F("text/plain"), error);
    } else {
        local_panel_web_redirect("/");
    }
}

static void _handleGet() {
    if (local_panel_web_is_allowed()) {
        _sendState();
    }
}

static void _handleSet() {
    if (!local_panel_web_is_allowed()) {
        return;
    }
    ESP8266WebServer* server = local_panel_web_server(_panel);
    if (server->header(API_HEADER) != "1") {
        server->send(403, F("application/json"), F("{\"error\":\"The header " API_HEADER ": 1 is missing\"}"));
        return;
    }
    const String error = _setAll("");
    if (error.length() > 0) {
        server->send(400, F("application/json"), "{\"error\":" + _json(error) + "}");
    } else {
        _sendState();
    }
}

//! Sets what the request asks for, all or nothing. Returns an error or an empty text
static String _setAll(const char* ignoredArg) {
    ESP8266WebServer* server = local_panel_web_server(_panel);
    bool found = false;
    for (int pass = 0; pass < 2; pass++) { // First check all, then set all
        for (int i = 0; i < server->args(); i++) {
            const String& name = server->argName(i);
            if (name == ignoredArg) {
                continue;
            }
            const local_panel_control_t* control = _findControl(name);
            if (control == NULL) {
                return "Unknown name: " + name;
            } else if (!local_panel_control_accepts(*control, server->arg(i))) {
                return "Wrong value for " + name;
            } else if (pass == 1) {
                control->set(server->arg(i));
            }
            found = true;
        }
    }
    if (!found) {
        return F("Nothing to set, send for example power=on");
    }
    _panel->state.pageUsed = true;
    return String();
}

static void _sendState() {
    String answer = "{\"id\":" + _json(_panel->state.id) + ",\"state\":{";
    bool first = true;
    for (int i = 0; i < _panel->numControls; i++) {
        if (_panel->controls[i].get != NULL) {
            answer += (first ? "" : ",") + _json(_panel->controls[i].name) + ":" + _json(_panel->controls[i].get());
            first = false;
        }
    }
    answer += "}}";
    ESP8266WebServer* server = local_panel_web_server(_panel);
    server->sendHeader(F("Cache-Control"), F("no-store"));
    server->send(200, F("application/json"), answer);
}

//==============================================================================
//  Private Function Implementation - Helpers
//==============================================================================

static const local_panel_control_t* _findControl(const String& name) {
    for (int i = 0; i < _panel->numControls; i++) {
        if (name == _panel->controls[i].name) {
            return &_panel->controls[i];
        }
    }
    return NULL;
}

//! Takes the next part of "a,b,c". Sets the pointer to NULL after the last one
static String _nextOption(const char** options) {
    String option;
    if (*options == NULL) {
        return option;
    }
    const char* c = *options;
    while (*c != '\0' && *c != ',') {
        option += *c++;
    }
    *options = (*c == ',') ? c + 1 : NULL;
    return option;
}

//! Text as JSON, with quotes
static String _json(const String& text) {
    String json = "\"";
    for (char c : text) {
        if (c == '"' || c == '\\') {
            json += '\\';
            json += c;
        } else if ((unsigned char)c < ' ') {
            char code[7];
            snprintf(code, sizeof(code), "\\u%04x", c);
            json += code;
        } else {
            json += c;
        }
    }
    return json + "\"";
}
