/**
 * @file local-panel-logic.hpp
 * @author Curt Henrichs
 * @brief Decides when to try a network and when the setup network is open
 * @version 0.1
 * @date 2026-12-30
 * @copyright Copyright (c) 2026
 * 
 * Used inside the library. Knows only time and facts and makes no WiFi calls itself, so that it
 * can be tested with made-up times.
 */

#ifndef LOCAL_PANEL_LOGIC_HPP
#define LOCAL_PANEL_LOGIC_HPP

//==============================================================================
//  Preprocessor Constants
//==============================================================================

#define LOCAL_PANEL_TRY_TIME             (20000UL)   //! Longest try to join a network (ms)
#define LOCAL_PANEL_PAUSE_TIME           (10000UL)   //! Between two tries (ms)
#define LOCAL_PANEL_AP_OPEN_TIME         (60000UL)   //! Without connection until the setup network opens (ms)
#define LOCAL_PANEL_AP_CLOSE_TIME        (60000UL)   //! Connected until the setup network closes (ms)
#define LOCAL_PANEL_PAGE_TIME            (300000UL)  //! No tries after the last use of the page (ms)

//==============================================================================
//  Public Data Structure Declaration
//==============================================================================

typedef enum _local_panel_mode {
    LOCAL_PANEL_IDLE,                //! No network to try
    LOCAL_PANEL_TRY_SAVED,           //! Trying the saved network
    LOCAL_PANEL_TRY_NEW,             //! Trying a network from the settings page
    LOCAL_PANEL_PAUSE,               //! Waiting for the next try
    LOCAL_PANEL_CONNECTED            //! On the home network
} local_panel_mode_t;

typedef struct _local_panel_logic {
    local_panel_mode_t mode = LOCAL_PANEL_IDLE;
    unsigned long modeTime = 0;     //! Start of the mode (ms)
    unsigned long offlineTime = 0;  //! Start of the time without connection (ms)
    unsigned long pageTime = 0;     //! Last use of the page (ms), if pageInUse
    bool pageInUse = false;         //! Used in the last LOCAL_PANEL_PAGE_TIME while not connected
    bool apOpen = false;            //! Setup network is open
} local_panel_logic_t;

/**
 * Facts for one step
 */
typedef struct _local_panel_inputs {
    bool connected = false;         //! On the home network right now
    bool hasNetwork = false;        //! A network is saved
    bool newNetwork = false;        //! The page asks to try another network, true for one step
    bool pageUsed = false;          //! A request came in since the last step
} local_panel_inputs_t;

/**
 * What to do now. Carry out in this order
 */
typedef struct _local_panel_actions {
    bool stopTry = false;           //! Give up the current try
    bool dropNew = false;           //! The new network did not work
    bool saveNew = false;           //! The new network works
    bool startSaved = false;        //! Begin a try with the saved network
    bool startNew = false;          //! Begin a try with the new network
    bool openAp = false;
    bool closeAp = false;
} local_panel_actions_t;

//==============================================================================
//  Public Function Prototypes
//==============================================================================

void local_panel_logic_begin(local_panel_logic_t* logic, unsigned long now);
/**
 * @brief Call often. Decides what to do at this moment
 */
local_panel_actions_t local_panel_logic_step(local_panel_logic_t* logic, const local_panel_inputs_t* in, unsigned long now);

//==============================================================================

#endif /*LOCAL_PANEL_LOGIC_HPP*/
