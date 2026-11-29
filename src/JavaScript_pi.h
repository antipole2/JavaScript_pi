/**************************************************************************
* Project:  OpenCPN
* Purpose:  JavaScript Plugin
* Author:   Tony Voss 16/05/2020
*
* Copyright Ⓒ 2026 by Tony Voss
*
* This program is free software; you can redistribute it and/or modify
* it under the terms of the GNU General Public License, under which
* you must including a copy of these terms in all copies
* https://www.gnu.org/licenses/gpl-3.0.en.html
***************************************************************************
*/
#ifndef JavaScript_pi_h
#define JavaScript_pi_h

#include "version.h"
#include "buildConfig.h"
#include "wx/wx.h"
#include <wx/event.h>
#include "trace.h"
#include <wx/fileconf.h>
#include "ocpn_plugin.h" //Required for OCPN plugin functions
#include "JavaScriptgui.h"
#include "toolsDialogImp.h"
#include <bitset>
#include "config.h"
#include "consolePositioning.h"

#define THROWCONSOLE(msg)               \
    do {                                \
        pConsole->prep_for_throw(pConsole->mpCtx, (msg)); \
        duk_throw(pConsole->mpCtx);                 \
    } while (0)
    
#define THROWTHISCONSOLE(msg)               \
    do {                                \
        prep_for_throw(mpCtx, (msg)); \
        duk_throw(mpCtx);                 \
    } while (0)
    
#define MAGIC_CBOR 0xD9		// use this as prefix to identify CBOR data in socket data

typedef enum FileOptions{
    DONT_CARE,
    MUST_EXIST,
    MUST_NOT_EXIST
} FileOptions;

// declare completion states after JavaScript code has run
// These must agree with statusesToString() in functions.cpp
typedef enum Completions {
    HAD_ERROR,  // avoid 'ERROR' - conflicts with "ERROR" defined in "wingdi.h", a Windows file
    TIMEOUT,	//Execution has timed out
    DONE,		// All done - no callbacks outstanding
    INEXIT,		// Has entered onExit execution
    STOPPED,	// script stopped by Stop button or because plugin is closing.  May yet run onExit
    MORETODO,	// script completed but there is more to do, such as callbacks
    INMAIN,		// main script is executing
    TOCHAIN,	// script ending by having executed a call tochainScript 
    CLOSED,		// script is stopped and context can be released
    CLOSING,    // needing to stop but not yet safe to release ctx yet
    CLEANING_UP, // in clearCallbacks - inhibit part of custom deleter
    EXECUTING,	// executing JavaScript code
    Completions_count
    } Completions;
typedef std::bitset<Completions_count> status_t;

typedef enum CallbackType {	// types of callback 
	CB_TIMER,
	CB_MESSAGE,
	CB_CONTEXT_MENU,
	CB_CONTEXT_SUBMENU,
	CB_NOTIFICATION,
	CB_N0183,
	CB_N2K,
	CB_SOCKET,
	CB_CLOSE,
	CB_NAVIGATION,
	CB_ACTIVELEG,
	CB_AIS,
	CB_DIALOGUE,
	CB_CONSOLE,
	CB_MOUSE_EVENTS,
	CallbackTypes_count
	} CallbackType;
typedef	std::bitset<CallbackTypes_count> setActive_t;			//status for optimising set-type callbacks
typedef int callbackID;
typedef	int pgn_t;

struct ocpnMessage{
	wxString message_id;
	wxString message_body;
	};

struct pgn_registration {	// entry recording pgns registered for given handle
	DriverHandle	handle;
	std::vector <pgn_t> pgns;	
	};
	
enum class JsMouseEvent {
    LeftDown	= 1,
    LeftUp		= 2,
    RightDown	= 4,
    RightUp		= 8,
    MiddleDown	= 16,
    MiddleUp	= 32,
    Dragging	= 64
};

//----------------------------------------------------------------------------------------------------------
//    The PlugIn Class Definition
//----------------------------------------------------------------------------------------------------------

#define CONSOLE_POSITION    -1          // Request default positioning of toolbar tool

class Console;

class Position {
public:
    double lat; double lon;
    };

class JavaScript_pi : public opencpn_plugin_121	// was 118
{
public:
    JavaScript_pi(void *ppimgr);
    ~JavaScript_pi(void);
    int m_leftclick_tool_id;
    
	//  The required PlugIn Methods
    int Init(void);
    bool DeInit(void);
    int GetAPIVersionMajor();
    int GetAPIVersionMinor();
    int GetPlugInVersionMajor();
    int GetPlugInVersionMinor();
    int GetPlugInVersionPatch();
    wxBitmap *GetPlugInBitmap();
    wxString GetCommonName();
    wxString GetShortDescription();
    wxString GetLongDescription();

//  The required override PlugIn Methods
    int GetToolbarToolCount(void);
    void OnToolbarToolCallback(int id);
    void OnContextMenuItemCallbackExt(int menuID, std::string identifier, std::string objectType, double lat, double lon);
    void SetCursorLatLon(double lat, double lon);
    void PreShutdownHook();

//  Optional plugin overrides
    void SetColorScheme(PI_ColorScheme cs);

//  Other public methods
    void SetPluginMessage             (wxString &message_id, wxString &message_body);
    void SetNMEASentence               (wxString &sentence);
    void SetAISSentence               (wxString &sentence);
    void SetPositionFixEx              (PlugIn_Position_Fix_Ex &pfix);
    void OnJavaScriptConsoleClose   ();
    bool SaveConfig			(void);	// so we can do saves
    void ShowPreferencesDialog (wxWindow* m_parent_window);
    void ShowTools (wxWindow* m_parent_window, int page);
    void SetCurrentViewPort(PlugIn_ViewPort &vp);
#ifdef KEYBOARD_EVENT_HOOK
    bool KeyboardEventHook(wxKeyEvent &event); 
#endif
	bool MouseEventHook(wxMouseEvent &event);
    ToolsClass *pTools {nullptr};   // points to the Tools dialogue if exists, else nullptr
    wxArrayString recentFiles;	// array of recent file strings
    wxSortedArrayString favouriteFiles; //array of favourite file strings
    std::vector<Console*> m_consoles;	// array of the consoles
    bool            mpPluginActive {false};
    wxWindow        *m_parent_window;
    bool            mShowingConsoles;
    bool			mRememberToggleStatus {false};
    int             m_display_width, m_display_height;
    wxFileConfig    *m_pconfig;
    wxString        mCurrentDirectory;
    PlugIn_Position_Fix_Ex  m_positionFix;  // latest position fix - if none yet, time is NULL
    Plugin_Active_Leg_Info m_activeLeg;     // latest active leg info
    Position        mCursorPosition;     // latest cursor position
    PlugIn_ViewPort m_currentViewPort;
    bool			m_showHelp {false};		// show help during first showing of consoles
    bool			m_floatOnParent {true};	//set the wxSTAY_ON_TOP style for windows
    bool			m_ODready {false};		// true if OpenDraw ready
    wxString		m_ODconfigString {""};		//	The OD config received in initial response
    ocpnMessage		m_lastMessageSet;		// last message received by set method.
    ocpnMessage		m_lastMessageSent;	// last message sent
    unsigned		m_mouseEventCount {0};	//  number of mouse events being processed - must not delete handlers if > 0
    setActive_t		m_SetActive;			// status bits for optimising handling of plugin callbacks
    std::vector<wxString> m_messages;		// vector of messages received
    // API 121 stuff
    std::unique_ptr<HostApi> 		m_host_api;
	HostApi121*		m_api_121 = nullptr;

        
    // console parking all stored in DIP units
    bool			m_parkingBespoke {false};	// true if using bespoke parking parameters
    int				m_parkingStub {CONSOLE_STUB};				// minimum width were name zero length
    int				m_parkingLevel {PARK_LEVEL};			// level below frame of parking
    int				m_parkFirstX {PARK_FIRST_X};			// inset of first park place from left edge of frame
    int				m_parkSep {PARK_SEP};					// separation between parked consoles
    
    bool            mTraceLevelStated {false};  // will be set true after first run of a script
    wxString        openCPNConfig {wxEmptyString};  // to store the OpenCPN config JSON
	bool			m_bShowJavaScript;	
	std::vector<pgn_registration> m_pgnRegistrations;	// will hold N2K pgn registrations here
	
#if TRACE_YES
	wxWindow*		mpTraceWindow	{nullptr};
	wxTextCtrl*		mpTraceTextCtrl {nullptr};	
#endif

private:
    wxBitmap        m_panelBitmap;
    bool            m_bJavaScriptShowIcon {true};
    bool            LoadConfig(void);
    };

#endif  // JavaScript_pi_h
