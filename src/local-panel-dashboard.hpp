/**
 * @file local-panel-dashboard.hpp
 * @author Curt Henrichs
 * @brief Page and API to control the device
 * @version 0.1
 * @date 2026-12-30
 * @copyright Copyright (c) 2026
 */

#ifndef LOCAL_PANEL_DASHBOARD_HPP
#define LOCAL_PANEL_DASHBOARD_HPP

//==============================================================================
//  Libraries
//==============================================================================

#include <Arduino.h>

//==============================================================================
//  Public Data Structure Declaration
//==============================================================================

typedef enum _local_panel_control_type {
    LOCAL_PANEL_CHOICE,          //! Row of buttons, options are the values: "on,off"
    LOCAL_PANEL_NUMBER,          //! Field, options are lowest and highest value: "0,24"
    LOCAL_PANEL_TIME,            //! Time of day, "07:00", no options
    LOCAL_PANEL_BUTTON,          //! One button, no options and no get
    LOCAL_PANEL_TEXT             //! Only shown, no options and no set
} local_panel_control_type_t;

/**
 * Something on the device that can be read or set
 */
typedef struct _local_panel_control {
    const char* name;                       //! In the API, letters, digits and underscores
    const char* label;                      //! On the page
    local_panel_control_type_t type;
    const char* options;
    String (*get)();                        //! Current value
    void (*set)(const String& value);       //! Gets a checked value. Must not wait, only note what to do
} local_panel_control_t;

//==============================================================================
//  Public Function Prototypes
//==============================================================================

struct _local_panel;

/**
 * @brief Used inside the library. Adds page and API to the web server
 */
void local_panel_dashboard_begin(struct _local_panel* panel);
/**
 * @brief True if the control accepts the value
 */
bool local_panel_control_accepts(const local_panel_control_t& control, const String& value);

//==============================================================================

#endif /*LOCAL_PANEL_DASHBOARD_HPP*/
