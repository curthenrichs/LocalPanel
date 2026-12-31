/**
 * @file local-node-logic.cpp
 * @author Curt Henrichs
 * @brief Decides when to try a network and when the setup network is open
 * @version 0.1
 * @date 2026-12-30
 * @copyright Copyright (c) 2026
 */

//==============================================================================
//  Libraries
//==============================================================================

#include "./local-node-logic.hpp"

//==============================================================================
//  Private Function Prototypes
//==============================================================================

static void _setMode(local_node_logic_t* logic, local_node_mode_t mode, unsigned long now);
static void _stepNetwork(local_node_logic_t* logic, const local_node_inputs_t* in, 
        local_node_actions_t* actions, unsigned long now);
static void _stepAp(local_node_logic_t* logic, const local_node_inputs_t* in, 
        local_node_actions_t* actions, unsigned long now);

//==============================================================================
//  Public Function Implementation
//==============================================================================

void local_node_logic_begin(local_node_logic_t* logic, unsigned long now) {
    *logic = local_node_logic_t();
    logic->modeTime = now;
    logic->offlineTime = now;
}

local_node_actions_t local_node_logic_step(local_node_logic_t* logic, const local_node_inputs_t* in, unsigned long now) {
    local_node_actions_t actions;

    // Using the page on the home network does not hold up the tries after a later loss
    if (logic->mode == LOCAL_NODE_CONNECTED) {
        logic->pageInUse = false;
    } else if (in->pageUsed) {
        logic->pageInUse = true;
        logic->pageTime = now;
    } else if (logic->pageInUse && (now - logic->pageTime) >= LOCAL_NODE_PAGE_TIME) {
        logic->pageInUse = false;
    }

    _stepNetwork(logic, in, &actions, now);
    _stepAp(logic, in, &actions, now);

    return actions;
}

//==============================================================================
//  Private Function Implementation
//==============================================================================

static void _setMode(local_node_logic_t* logic, local_node_mode_t mode, unsigned long now) {
    if (logic->mode == LOCAL_NODE_CONNECTED) {
        logic->offlineTime = now;
    }
    logic->mode = mode;
    logic->modeTime = now;
}

static void _stepNetwork(local_node_logic_t* logic, const local_node_inputs_t* in, 
        local_node_actions_t* actions, unsigned long now) {
    const unsigned long elapsed = now - logic->modeTime;
    const bool trying = (logic->mode == LOCAL_NODE_TRY_SAVED || logic->mode == LOCAL_NODE_TRY_NEW);

    if (in->newNetwork) { // Comes first, in->connected is still about the old network
        actions->stopTry = trying;
        actions->startNew = true;
        _setMode(logic, LOCAL_NODE_TRY_NEW, now);
        return;
    }

    switch (logic->mode) {
        case LOCAL_NODE_IDLE:
            if (in->hasNetwork) {
                actions->startSaved = true;
                _setMode(logic, LOCAL_NODE_TRY_SAVED, now);
            }
            break;

        case LOCAL_NODE_TRY_SAVED:
        case LOCAL_NODE_TRY_NEW:
            if (in->connected) {
                actions->saveNew = (logic->mode == LOCAL_NODE_TRY_NEW);
                _setMode(logic, LOCAL_NODE_CONNECTED, now);
            } else if (elapsed >= LOCAL_NODE_TRY_TIME) {
                actions->stopTry = true;
                if (logic->mode == LOCAL_NODE_TRY_SAVED) {
                    _setMode(logic, LOCAL_NODE_PAUSE, now);
                } else {
                    // Back to the old network, if there is one
                    actions->dropNew = true;
                    actions->startSaved = in->hasNetwork;
                    _setMode(logic, in->hasNetwork ? LOCAL_NODE_TRY_SAVED : LOCAL_NODE_IDLE, now);
                }
            }
            break;

        case LOCAL_NODE_PAUSE:
            if (elapsed >= LOCAL_NODE_PAUSE_TIME && !logic->pageInUse) {
                actions->startSaved = true;
                _setMode(logic, LOCAL_NODE_TRY_SAVED, now);
            }
            break;

        case LOCAL_NODE_CONNECTED:
            if (!in->connected) {
                actions->startSaved = true;
                _setMode(logic, LOCAL_NODE_TRY_SAVED, now);
            }
            break;
    }
}

static void _stepAp(local_node_logic_t* logic, const local_node_inputs_t* in, 
        local_node_actions_t* actions, unsigned long now) {

    if (logic->mode == LOCAL_NODE_CONNECTED) {
        // Stays open for a moment, so that the page can still show the new address
        actions->closeAp = logic->apOpen && (now - logic->modeTime) >= LOCAL_NODE_AP_CLOSE_TIME;
        logic->apOpen = logic->apOpen && !actions->closeAp;

    } else if (!logic->apOpen) {
        actions->openAp = !in->hasNetwork || (now - logic->offlineTime) >= LOCAL_NODE_AP_OPEN_TIME;
        logic->apOpen = actions->openAp;
    }
}
