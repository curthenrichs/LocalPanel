/**
 * @file local-node-logic.hpp
 * @author Curt Henrichs
 * @brief Decides when to try a network and when the setup network is open
 * @version 0.1
 * @date 2026-12-30
 * @copyright Copyright (c) 2026
 * 
 * Used inside the library. Knows only time and facts and makes no WiFi calls itself, so that it
 * can be tested with made-up times.
 */

#ifndef LOCAL_NODE_LOGIC_HPP
#define LOCAL_NODE_LOGIC_HPP

//==============================================================================
//  Preprocessor Constants
//==============================================================================

#define LOCAL_NODE_TRY_TIME             (20000UL)   //! Longest try to join a network (ms)
#define LOCAL_NODE_PAUSE_TIME           (10000UL)   //! Between two tries (ms)
#define LOCAL_NODE_AP_OPEN_TIME         (60000UL)   //! Without connection until the setup network opens (ms)
#define LOCAL_NODE_AP_CLOSE_TIME        (60000UL)   //! Connected until the setup network closes (ms)
#define LOCAL_NODE_PAGE_TIME            (300000UL)  //! No tries after the last use of the page (ms)

//==============================================================================
//  Public Data Structure Declaration
//==============================================================================

typedef enum _local_node_mode {
    LOCAL_NODE_IDLE,                //! No network to try
    LOCAL_NODE_TRY_SAVED,           //! Trying the saved network
    LOCAL_NODE_TRY_NEW,             //! Trying a network from the settings page
    LOCAL_NODE_PAUSE,               //! Waiting for the next try
    LOCAL_NODE_CONNECTED            //! On the home network
} local_node_mode_t;

typedef struct _local_node_logic {
    local_node_mode_t mode = LOCAL_NODE_IDLE;
    unsigned long modeTime = 0;     //! Start of the mode (ms)
    unsigned long offlineTime = 0;  //! Start of the time without connection (ms)
    unsigned long pageTime = 0;     //! Last use of the page (ms), if pageInUse
    bool pageInUse = false;         //! Used in the last LOCAL_NODE_PAGE_TIME while not connected
    bool apOpen = false;            //! Setup network is open
} local_node_logic_t;

/**
 * Facts for one step
 */
typedef struct _local_node_inputs {
    bool connected = false;         //! On the home network right now
    bool hasNetwork = false;        //! A network is saved
    bool newNetwork = false;        //! The page asks to try another network, true for one step
    bool pageUsed = false;          //! A request came in since the last step
} local_node_inputs_t;

/**
 * What to do now. Carry out in this order
 */
typedef struct _local_node_actions {
    bool stopTry = false;           //! Give up the current try
    bool dropNew = false;           //! The new network did not work
    bool saveNew = false;           //! The new network works
    bool startSaved = false;        //! Begin a try with the saved network
    bool startNew = false;          //! Begin a try with the new network
    bool openAp = false;
    bool closeAp = false;
} local_node_actions_t;

//==============================================================================
//  Public Function Prototypes
//==============================================================================

void local_node_logic_begin(local_node_logic_t* logic, unsigned long now);
/**
 * @brief Call often. Decides what to do at this moment
 */
local_node_actions_t local_node_logic_step(local_node_logic_t* logic, const local_node_inputs_t* in, unsigned long now);

//==============================================================================

#endif /*LOCAL_NODE_LOGIC_HPP*/
