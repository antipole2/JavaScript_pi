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

#include "duktape.h"
#include "JavaScript_pi.h"
#include "JavaScriptgui_impl.h"
#include "ocpn_duk.h"
#include <string>
#include <wx/filedlg.h>
#include <wx/msgdlg.h>
#include <wx/event.h>
#include <wx/textfile.h>
#include <wx/file.h>
#include <wx/clipbrd.h>
#include <wx/dataobj.h>
#include <wx/arrstr.h>
#include <wx/utils.h>
#include "jsDialog.h"
#include <wx/socket.h>
#include <climits>
#include <cmath>
#include <limits>

/*  On hold for now - cannot find a way of handling the variable arguments
 // sprintf function
 static duk_ret_t duk_sprintf(duk_context *ctx) {
 const char *duk_push_string(duk_context *ctx, const char *str);
 const char *duk_to_string(duk_context *ctx, duk_idx_t idx);
 const char *duk_push_sprintf(duk_context *ctx, const char *fmt, ...);
 duk_int_t duk_get_type(duk_context *ctx, duk_idx_t idx);
 duk_idx_t nargs;  // number of args in call
 
 nargs = duk_get_top(ctx);
 cout << "  sprintf - nargs=" << nargs <<"\n";
 cout << "arg0 is type:" << duk_get_type(ctx, 0) << " and value:" << duk_to_string(ctx,0) << "\n";
 cout << "arg1 is type:" << duk_get_type(ctx, 1) << " and value:" << duk_to_string(ctx,1) << "\n";
 cout << "sprintf gives:" << duk_push_sprintf(ctx, duk_to_string(ctx,0), duk_to_string(ctx,1)) << "\n";
 
 return (1);
 //    return (*duk_push_sprintf(ctx, "meaning of life: %d, name", 42));
 }
 */

extern JavaScript_pi *pJavaScript_pi;
Console* findConsoleByCtx(duk_context *ctx);
Console* findConsoleByName(wxString name);
void throwErrorByCtx(duk_context *ctx, wxString message);
wxString resolveFileName(wxString inputName, Console* pConsole, int options);
wxString getTextFile(wxString fileString, wxString* text, int timeOut);
wxString JScleanOutput(wxString given);
void cancelCallbackPerCtx(duk_context *ctx, Console* pConsole, CallbackType type, wxString callbackName);

void limitOutput(wxStyledTextCtrl* pText){
	// given output text area, ensure does not exceed size limit and scroll to end
	int maxLength = 100000;	// max chars allowed
	int textLength = pText->GetTextLength();
	if (textLength > maxLength) {
		wxString deleted = "<Text has been deleted>\n";
		pText->DeleteRange(0, textLength - maxLength);
		// to avoid leaving a part tine, we will look for a new line near top
		int newlinePos = pText->FindText(0, 100, wxString("\n"));
		if (newlinePos != wxSTC_INVALID_POSITION) pText->DeleteRange(0, newlinePos+1);
		// now we will insert a coloured note at the start
		pText->InsertText(0, deleted);
#if (wxVERSION_NUMBER < 3100)
        pText->StartStyling(0,255);   // 2nd parameter included Linux still using wxWidgets v3.0.2
#else
		pText->StartStyling(0);
#endif
		pText->SetStyling(deleted.Length(), STYLE_BLUE);
		}
	pText->ScrollToEnd();
	}
    
wxString js_formOutput(duk_context *ctx){
    duk_idx_t nargs;  // number of args in call
    wxString output = wxEmptyString;
    
    nargs = duk_get_top(ctx);
//   MAYBE_DUK_DUMP
    for(int i = 0; i<nargs; i++){
    	TRACE(345, wxString::Format("Arg %i is type %i", i, duk_get_type(ctx, i)));
        switch (duk_int_t type = duk_get_type(ctx, i)){
            case DUK_TYPE_STRING:
            	output += duk_to_string(ctx,i);  // mangles º character on Windows!
            	break;
            case DUK_TYPE_NUMBER:
            	if (duk_is_nan(ctx, i)) output += "<NaN>";
            	else {
            		wxString number = duk_to_string(ctx,i);  // mangles º character on Windows!
            		if (number == "Infinity") number = "<infinity>";
            		output += number;
            		}
                break;
            case DUK_TYPE_BOOLEAN:
                output += ((duk_to_boolean(ctx,i) == 1) ? "true":"false");
                break;
            case DUK_TYPE_OBJECT:
            	if (duk_is_ecmascript_function(ctx, i)){
            		output += "<func>";
            		duk_get_prop_string(ctx, i, "name");
            		const char* name = duk_require_string(ctx, -1);
					if (name) output += name;
            		duk_pop(ctx);
            		}
            	else {
  	              duk_json_encode(ctx, i);
 	               output += duk_to_string(ctx,i);
 	               }
                break;
            case DUK_TYPE_NULL:
            	output += "<null>";
				break;
            case DUK_TYPE_UNDEFINED:
                findConsoleByCtx(ctx)->prep_for_throw(ctx, "output - arg " + to_string(i) + " is undefined");
                duk_throw(ctx);
            default:
                findConsoleByCtx(ctx)->prep_for_throw(ctx, "output - arg " + to_string(i) + " of unexpected type " + to_string(type));
                duk_throw(ctx);
	        }
    	}
	output = JScleanOutput(output);	// internally, we are using PSEUDODEGREE to represent degree - convert any back
    return(output);
}

void appendStyledText(wxString text, wxStyledTextCtrl* window, int colour){
	// Append coloured text to window
	int long beforeLength, afterLength;
	beforeLength = window->GetTextLength(); // where we are before adding text
	window->AppendText(text);
	afterLength = window->GetTextLength(); // where we are after adding text
#if (wxVERSION_NUMBER < 3100)
    window->StartStyling((int)beforeLength,255);   // 2nd parameter included Linux still using wxWidgets v3.0.2
#else
    window->StartStyling((int)beforeLength);
#endif
	window->SetStyling((int)(afterLength-beforeLength), colour);
	TRACE(24, wxString::Format("Styled text '%s' colour %i  start %li  end %li  length %i", text, colour,
		beforeLength, afterLength, (int)(afterLength-beforeLength)));
	}

duk_ret_t print_coloured(duk_context *ctx, int colour) {   // print arguments on stack in colour
    wxStyledTextCtrl* output_window;
    Console *pConsole = findConsoleByCtx(ctx);
    
    pConsole->Show(); // make sure console is visible
	pConsole->makeBigEnough();
    output_window = pConsole->m_Output;
    appendStyledText(js_formOutput(ctx),output_window, colour);
    limitOutput(output_window);
    return(0);
}

void onDismissAlert(wxCommandEvent & event){
    // here when alert to be dismissed
    jsButton *button = wxDynamicCast(event.GetEventObject(), jsButton);
    Console *pConsole = button->pConsole;
    TRACE(3,pConsole->mConsoleName + "alert dismissed ");
    pConsole->clearAlert();
    if (!pConsole->isWaiting()) {
        pConsole->wrapUp(DONE);
        }
    }

static duk_ret_t duk_alert(duk_context *ctx) {   // create or add to an alert  box with dismiss button
    duk_idx_t nargs = duk_get_top(ctx);  // number of args in call
    Console *pConsole = findConsoleByCtx(ctx);
    JsDialog *alert = pConsole->mAlert.palert;    // any existing alert
    extern JavaScript_pi* pJavaScript_pi;
    
    if (nargs == 0){    // just return present state
        duk_push_boolean(ctx, (alert != nullptr) ? true : false);
        return 1;
        }
    // if called with single argument of false, is attempt to cancel any open alert
    // cancel any existing alert and return true if there was one
    if (nargs == 1 && duk_is_boolean(ctx, -1) && !duk_get_boolean(ctx, -1)){
        duk_pop(ctx);   // the argument
        if (alert != nullptr){
            // there is an alert displayed
            pConsole->clearAlert();
            duk_push_boolean(ctx, true);
            }
        else duk_push_boolean(ctx, false);
        return 1;
        }
    // we have alert text to display
    if (pConsole->mAlert.alertText.length() > 0) pConsole->mAlert.alertText += "\n";// Insert newline after any existing text
    pConsole->mAlert.alertText += js_formOutput(ctx); // add text to any existing
    if (alert != nullptr){  // clear any existing alert being displayed
        pConsole->mAlert.palert->Close();
        pConsole->mAlert.palert->Destroy();
        }
    alert = new JsDialog(pJavaScript_pi->m_parent_window,  wxID_ANY, pConsole->mConsoleName, pConsole->FromDIP(pConsole->mAlert.position),
    	wxDefaultSize, wxCAPTION | wxSTAY_ON_TOP | wxBORDER_RAISED);
    alert->SetBackgroundColour(*wxYELLOW);
    wxBoxSizer* boxSizer = new wxBoxSizer(wxVERTICAL);  // A top-level sizer
    alert->SetSizer(boxSizer);
    wxStaticText* staticText = new wxStaticText( alert, wxID_STATIC, pConsole->mAlert.alertText, wxDefaultPosition, wxDefaultSize, wxALIGN_LEFT );
    boxSizer->Add(staticText, 0, wxALIGN_LEFT|wxALL, 5);
    wxBoxSizer* buttonBox = new wxBoxSizer(wxHORIZONTAL);
    boxSizer->Add(buttonBox, 0, wxALIGN_CENTER_HORIZONTAL|wxALL, 5);
    jsButton* button = new jsButton ( pConsole, alert, wxNewId(), _("Dismiss"), wxDefaultPosition, wxDefaultSize, 0 );
    buttonBox->Add(button, 0, wxALIGN_CENTER_VERTICAL|wxALL, 5);
    alert->Bind(wxEVT_BUTTON, &onDismissAlert, wxID_ANY);
    alert->Fit();
    alert->Show(true);
    pConsole->mAlert.palert = alert;  // remember
    pConsole->mWaitingCached = pConsole->mWaiting = true;
    duk_pop_n(ctx, nargs);  // pop all the arguments
    duk_push_boolean(ctx, true);
    return 1;
    }

static duk_ret_t duk_result(duk_context *ctx) {   // result
    Console *pConsole = findConsoleByCtx(ctx);
    pConsole->m_explicitResult = true;
    if (duk_get_top(ctx) > 0) {// called with args
        pConsole->m_result = js_formOutput(ctx);
        pConsole->m_explicitResult = true;
        duk_pop(ctx);
        }
    duk_push_string(ctx, pConsole->m_result);
    return (1); // return present result
    }

static duk_ret_t duk_print(duk_context *ctx) {   // print
    duk_ret_t result = 0;
    Console *pConsole = findConsoleByCtx(ctx);
    pConsole->Show(); // make sure console is visible
    pConsole->makeBigEnough();
    pConsole->m_Output->AppendText(js_formOutput(ctx));
    limitOutput(pConsole->m_Output);
    return (result);
    }

static duk_ret_t duk_print_red(duk_context *ctx) {   // print in red
    return (print_coloured(ctx, STYLE_RED));
    }

static duk_ret_t duk_print_orange(duk_context *ctx) {   // print in orange
    return (print_coloured(ctx, STYLE_ORANGE));
    }

static duk_ret_t duk_print_green(duk_context *ctx) {   // print in green
    return (print_coloured(ctx, STYLE_GREEN));
    }

static duk_ret_t duk_print_blue(duk_context *ctx) {   // print in blue
    return (print_coloured(ctx, STYLE_BLUE));
    }

/*	doesn't seem to work
    static duk_ret_t duk_print_bold(duk_context *ctx) {   // print bold
    return (print_coloured(ctx, STYLE_BOLD));
    }
*/

static duk_ret_t duk_print_ul(duk_context *ctx) {   // print underlined
   return (print_coloured(ctx, STYLE_UNDERLINE));
  }

static duk_ret_t duk_log(duk_context *ctx) {   // log message
    duk_ret_t result = 0;
    wxLogMessage(js_formOutput(ctx));
    return (result);
    }
    
static duk_ret_t argsToString(duk_context *ctx){	// script access to this function
	wxString result = js_formOutput(ctx);
	duk_pop_n(ctx, duk_get_top(ctx));
	duk_push_string(ctx, result);
	return 1;
	}
    
void onMessageButton(wxCommandEvent & event)
	{
	jsButton* button = wxDynamicCast(event.GetEventObject(), jsButton);
    Console* pConsole = button->pConsole;
    pConsole->mpMessageDialog->EndModal(button->GetId());
	}
	
void onMove(wxMoveEvent & event){
	TRACE(29, "Move event");
	}
	
static duk_ret_t duk_message(duk_context *ctx) {   // show modal dialogue
    // messageBox(message [, "YesNo", caption]);
    // NB This feature should be able to use wxMessageBox() and would be very much simpler
    // But wxMessageBox cannot be cancelled (EndModal()) as needed by consoleClose
    // So we implement it with wxDialog and cope with the complexity, including having to have a handler for "YesNo" above
    duk_idx_t nargs = duk_get_top(ctx);  // number of args in call
    Console *pConsole = findConsoleByCtx(ctx);
    if (nargs > 3) {
		pConsole->prep_for_throw(ctx, "messageBox called with invalid number of args");
		duk_throw(ctx);
		}
    if (nargs < 1 || !duk_is_string(ctx, 0)) {
        pConsole->prep_for_throw(ctx, "messageBox requires a message string");
        duk_throw(ctx);
        }
    if (nargs > 2 && !duk_is_string(ctx, 2)) {
        pConsole->prep_for_throw(ctx, "messageBox caption must be a string");
        duk_throw(ctx);
        }

    wxString buttonType;
    int answer;    
    wxString ok = "OK";
    wxString yesNo = "YesNo";
    wxString caption = "JavaScript " + pConsole->mConsoleName;
    wxString message = duk_require_string(ctx, 0);
    message = JScleanOutput(message);	// internally, we are using PSEUDODEGREE to represent degree - convert any back
    if (nargs > 1){
        wxString arg2 = duk_require_string(ctx,1);
        if (arg2 == yesNo) buttonType = arg2;
        else if ((arg2 == ok) || (arg2 == wxEmptyString)) buttonType = ok;
        else {
        	pConsole->prep_for_throw(ctx, "messageBox invalid 2nd arg");
        	duk_throw(ctx);
        	}
        }
    else buttonType = ok;
    if (nargs == 3) caption = duk_require_string(ctx, 2);
    duk_pop_n(ctx, nargs);
    // we attach this dialogue to the canvas window so console not forced to front on dismiss
	wxDialog *dialog = new wxDialog(pJavaScript_pi->m_parent_window, wxID_ANY, caption, wxDefaultPosition, wxDefaultSize,   wxRESIZE_BORDER | wxCAPTION | wxSTAY_ON_TOP);
    wxBoxSizer* topSizer = new wxBoxSizer(wxVERTICAL);  // A top-level sizer
    dialog->SetSizer(topSizer);
    wxBoxSizer* boxSizer = new wxBoxSizer(wxVERTICAL); // A second box sizer to give more space around the controls
    topSizer->Add(boxSizer, 0, wxALIGN_CENTER_HORIZONTAL|wxALL, 5);
    wxStaticText* staticText = new wxStaticText( dialog, wxID_STATIC, message, wxDefaultPosition, wxDefaultSize, wxALIGN_CENTER );
    boxSizer->Add(staticText, 0, wxALIGN_CENTER|wxALL, 5);
    wxBoxSizer* buttonBoxSizer = new  wxBoxSizer(wxHORIZONTAL);
    jsButton* cancel = new jsButton(pConsole, dialog, wxID_CANCEL, "Cancel",wxDefaultPosition);
    buttonBoxSizer->Add(cancel, 0, wxALIGN_CENTER_VERTICAL|wxALL, 5);
    if (buttonType == ok){
	    jsButton* OK = new jsButton(pConsole, dialog, wxID_OK, ok, wxDefaultPosition);
	    OK->SetDefault();
		buttonBoxSizer->Add(OK, 0, wxALIGN_CENTER_VERTICAL|wxALL, 5);
		}
	else if (buttonType == yesNo){
		jsButton* Yes = new jsButton(pConsole, dialog, wxID_YES,"Yes",wxDefaultPosition);
		buttonBoxSizer->Add(Yes, 0, wxALIGN_CENTER_VERTICAL|wxALL, 5);
		jsButton* No = new jsButton(pConsole, dialog, wxID_NO, "No",wxDefaultPosition);
		buttonBoxSizer->Add(No, 0, wxALIGN_CENTER_VERTICAL|wxALL, 5);
		}
	else {
		pConsole->prep_for_throw(ctx, "messageBox invalid 2nd arg");
		duk_throw(ctx);
		}
	boxSizer->Add(buttonBoxSizer, 0, wxALIGN_CENTER_HORIZONTAL|wxALL, 2);
	dialog->Bind(wxEVT_BUTTON, &onMessageButton, wxID_ANY);
	dialog->Fit();
	pConsole->mpMessageDialog = dialog;
	pConsole->mModalCount++;
	answer = dialog->ShowModal();
	pConsole->mModalCount--;
    switch (answer) {
    	case -1:	// modal was closed by consoleClose()
    		pConsole->mStatus.set(CLOSING); // note special case
    		// now fall through to get out
        case wxID_CANCEL:
            answer = 0;
            break;
//            pConsole->prep_for_throw(ctx, "messageBox cancelled");
//            duk_throw(ctx);
        case wxID_OK:
            answer = 1;
            break;
        case wxID_YES:
        	answer = 2;
            break;
        case wxID_NO:
            answer = 3;
            break;
        default:
        	pConsole->prep_for_throw(ctx, "messageBox logic error");
        	duk_throw(ctx);
        }
	pConsole->mpMessageDialog->Destroy();
    pConsole->mpMessageDialog = nullptr;
    pConsole->startTimeout();
    duk_push_int(ctx, answer);
    return(1);
    }


#if 0
// On hold for now - variable arguments of variable types defeated me
static duk_ret_t duk_format(duk_context *ctx) {   // format text
    MAYBE_DUK_DUMP
    duk_push_sprintf(<#duk_context *ctx#>, <#const char *fmt, ...#>)
    void *ptr;
    int argCount;
    const char *fmt;
    const char *arg1s, *arg2s, *arg3s;
    int arg1i, arg2i, arg3i;
    double arg1n, arge2n, arg3n;
    bool arge1b, arge2b, arg3b;
    
    cout<< "entered duk_format\n";
    MAYBE_DUK_DUMP
    argCount = duk_get_top(ctx);
    if (argCount > 1){
        
    }
    fmt = duk_require_string(ctx, -3);
    arg1 = duk_require_string(ctx, -2);
    arg2 = duk_require_string(ctx, -1);
    duk_pop_3(ctx);
    MAYBE_DUK_DUMP
    duk_push_sprintf(ctx, fmt, arg1);
    MAYBE_DUK_DUMP
    return (1);
}
#endif

static duk_ret_t duk_read_text_file(duk_context *ctx) {  // read in a text file
    // read in a text file
    extern JavaScript_pi* pJavaScript_pi;
    wxString filePath, fileString, lineOfFile, text, result;
    wxString JScleanString(wxString line);
    Console *pConsole = findConsoleByCtx(ctx);
    
    filePath = duk_require_string(ctx,0);
    duk_pop(ctx);  // finished with that
	filePath = resolveFileName(filePath, pConsole, 0);
	if (filePath == wxEmptyString) {
		pConsole->prep_for_throw(ctx, "readTextFile: no file selected");
		duk_throw(ctx);
		}
    result = getTextFile(filePath, &text, 10);
    if (result != wxEmptyString) {
		pConsole->prep_for_throw(ctx, result);
		duk_throw(ctx);
		}
    text = JScleanString(text);
    duk_push_string(ctx, text);
    return 1;
    };

static duk_ret_t duk_write_text_file(duk_context *ctx) {  // write a text file
	// filewriteTextFile(text, fileName, access)
    wxString fileNameGiven,fileString, outcome, text;
    wxFileName filePath;
    Console *pConsole = findConsoleByCtx(ctx);
    
    text = duk_require_string(ctx, 0);
    text = JScleanOutput(text);
    fileNameGiven = duk_require_string(ctx,1);
    int access = (FileOptions)duk_require_int(ctx, 2);
    duk_pop_3(ctx);  // finished with arguments
    if ((access < 0) || (access > 2)) {
		pConsole->prep_for_throw(ctx, wxString::Format("writeTextFile access %i invalid", access));
		duk_throw(ctx);
		}
    std::vector<wxFile::OpenMode> modes {wxFile::write_excl, wxFile::write, wxFile::write_append};	// bespoke list
    wxFile::OpenMode mode = modes[access];
    fileString = resolveFileName(fileNameGiven, pConsole, mode);
    if ((fileNameGiven.substr(0, 1) == "?") && (access == 0)){	// write_excl && "?"
    	// if file already exists and we are here, user must have chosen to overwrite it, so we allow it to overwrite in next bit
    	access = 1;	
    	}
    wxFile* theFile = new wxFile();
    bool OK;
    if (access == 0) OK = theFile->Create(fileString, false);	// must not exist
    else if (access == 1) OK = theFile->Create(fileString, true);	// may exist and overwrite
    else OK = theFile->Open(fileString, wxFile::write_append);	// open for append
    if (!OK) {
    	delete theFile;	// delete because throw seems not to clean up
		pConsole->prep_for_throw(ctx, "writeTextFile failed to open file");
		duk_throw(ctx);
		}
    OK = theFile->Write(text);
    if (!OK) {
        delete theFile;
		pConsole->prep_for_throw(ctx, "writeTextFile failed to write text");
		duk_throw(ctx);
		}
	theFile->Close();
	delete theFile;
    return 0;
    };

duk_ret_t duk_require(duk_context *ctx){ // the module search function
    wxString fileNameGiven, fileString, script, outcome, resolved;
    wxFileName filePath;
//    wxTextFile inputFile;
//    wxFileName homeDirectory;
    wxString JScleanString(wxString line);
    bool loadComponent(duk_context *ctx, wxString name);
    Console *pConsole = findConsoleByCtx(ctx);
    wxString extension = "";
    
    if (pConsole->mStatus.test(INEXIT)) {
		pConsole->prep_for_throw(ctx, "require within onExit function");
		duk_throw(ctx);
		}
    fileNameGiven = duk_to_string(ctx,0);
    duk_pop(ctx);  // finished with that
    filePath = wxFileName(fileNameGiven);
    TRACE(45, "Require - fileGivenName: " + fileNameGiven);
    if ((filePath.GetDirCount() == 0) && !filePath.HasExt() && fileNameGiven.substr(0, 1) != "?"){ // simple file name
        if (loadComponent(ctx, fileNameGiven)) {
            // above we will have loaded a C++ component if it matches
            return 1;
            }
        else {  // we will look for it in the built-in scripts
            // this updated for ocpn v5.5
            TRACE(45, "Require - looking for built-in script");
            fileString = GetPluginDataDir("JavaScript_pi");
            filePath.SetPath(fileString);
            filePath.AppendDir("data");
            filePath.AppendDir("scripts");
            if (fileNameGiven == "canboat"){	// special case added Dec 2024
				extension = ".json";
            	}
            else extension = ".js";
            filePath.SetFullName(fileNameGiven + extension);
            TRACE(45, "Require - looking to load built-in script: " + filePath.GetFullPath());
            if (!filePath.FileExists()){
                pConsole->prep_for_throw(ctx, "require - " + fileNameGiven + " not in built-in scripts");
                duk_throw(ctx);
                }
            if (!filePath.IsFileReadable()) {
				pConsole->prep_for_throw(ctx, "readTextFile " + filePath.GetFullPath() + " not readable");
				duk_throw(ctx);
				}
            // ready to go
            resolved = filePath.GetFullPath();
            TRACE(45, "Require - found built-in script");
            }
        }
    else{   // not a built-in or library script - we will hunt for it
        TRACE(45, "Require - hunting for script");
        resolved = resolveFileName(fileNameGiven, pConsole, 0);
        }
    TRACE(45, "Require - resolved to: " + resolved);
    outcome = getTextFile(resolved, &script, 10);
    if (outcome != wxEmptyString){
    	pConsole->prep_for_throw(ctx, "require readTextFile error: " + outcome);
		duk_throw(ctx);
    	}
    script = JScleanString(script);
    duk_push_string(ctx, script);	// text of file on stack
    if (extension == ".json") return 1;// Just return text
    // else we will compile js
    duk_push_string(ctx, resolved); // the file name for trace back
    if (duk_pcompile(ctx, DUK_COMPILE_FUNCTION)){
        pConsole->prep_for_throw(ctx, duk_safe_to_string(ctx, -1));
        duk_throw(ctx);
        }
    return(1);
    };
	
void setupSeconds(duk_context *ctx, bool persistant){
	// create a callback entry to call fuction with argument at timeToCall
	// called with onSeconds(function, time [, parameter])
    Console* pConsole = findConsoleByCtx(ctx);
	duk_idx_t nargs = duk_get_top(ctx);  // number of args in call
	if (duk_is_callable(ctx, 0)){
		if (!duk_is_number(ctx, 1)){
			pConsole->prep_for_throw(ctx, "onSeconds called without time");
			duk_throw(ctx);
			}
		if (pConsole->mStatus.test(INEXIT)) {
			pConsole->prep_for_throw(ctx, "onSeconds within onExit function");
			duk_throw(ctx);
			}
		if (nargs > 3) {
			pConsole->prep_for_throw(ctx, "onSeconds requires no more than three arguments");
			duk_throw(ctx);
			}
		double seconds = duk_get_number(ctx, 1);	//time in seconds
		if (!std::isfinite(seconds) || seconds <= 0 || seconds > (double)INT_MAX / 1000.0) {
		    pConsole->prep_for_throw(ctx, "Invalid timer interval");
 			 duk_throw(ctx);
    		}
		int timeMs = (int)std::ceil(seconds * 1000.0);	//interval in msec
		wxString argument = wxEmptyString;
		if (nargs == 3) argument = duk_to_string(ctx, 2);
		std::shared_ptr<callbackEntry> pEntry = pConsole->newCallbackEntry(CB_TIMER);
		pEntry->func_heapptr = duk_get_heapptr(ctx, 0);
		pEntry->parameter = argument;
		pEntry->timer = make_shared<wxTimer>();
		pEntry->id = pEntry->timer->GetId();
		pEntry->persistant = persistant;	// not actually used with timer but record for dump etc.
		pEntry->timer->Bind(wxEVT_TIMER, &Console::HandleTimer, pConsole);
		bool ok = pEntry->timer->Start(timeMs, persistant ? wxTIMER_CONTINUOUS : wxTIMER_ONE_SHOT);
		if (!ok) {
			pConsole->mCallbacks.pop_back(); // don't need this anymore
			duk_pop_n(ctx, nargs);
			pConsole->prep_for_throw(ctx, "Unable to start timer");
 			duk_throw(ctx);
    		}
		pConsole->mWaitingCached = false;
		TRACE(66, wxString::Format("setTimedCallback time %i,  argument %s mCallBacks length %i",
			timeMs, argument, pConsole->mCallbacks.size()));
		duk_pop_n(ctx, nargs);	// finished with call
		duk_push_int(ctx, pEntry->id); 	
		}
	else cancelCallbackPerCtx(ctx, pConsole, CB_TIMER, "onTimer");
	}

static duk_ret_t onSeconds(duk_context *ctx) {  // call function after milliseconds elapsed
	setupSeconds(ctx, false);
    return 1;
	};
	
static duk_ret_t onAllSeconds(duk_context *ctx) {  // call function after milliseconds elapsed
	setupSeconds(ctx, true);
    return 1;
	};

static duk_ret_t duk_timeAlloc(duk_context *ctx) {   // time allocation
    Console *pConsole = findConsoleByCtx(ctx);
    wxLongLong timeLeft =  pConsole->m_pcall_endtime - wxGetUTCTimeMillis();
    if (timeLeft < 0)  timeLeft = 0;    // have captured time left
        if (duk_get_top(ctx) > 0 ){
        // was called with argument - use to set new allocatins
        double requested = duk_get_number(ctx, -1);
        if (!duk_is_number(ctx, -1) || !std::isfinite(requested) ||
                requested < 0 || requested > (double)INT_MAX) {
            pConsole->prep_for_throw(ctx, "timeAlloc requires a value between 0 and INT_MAX");
            duk_throw(ctx);
            }
        int allocation = (int)requested;
        pConsole->m_time_to_allocate = allocation;
        duk_pop(ctx);
        }
    pConsole->m_pcall_endtime = wxGetUTCTimeMillis() + pConsole->m_time_to_allocate;  // grant more time
    duk_push_number(ctx, timeLeft.GetValue());   // will return time that was left
    return (1);
	}

static duk_ret_t duk_stopScript(duk_context *ctx) {
    duk_idx_t nargs = duk_get_top(ctx);  // number of args in call
    Console *pConsole = findConsoleByCtx(ctx);
    if (pConsole->mModalCount > 0){
    	// There is a modal window about - cannot stop
    	pConsole->message(STYLE_RED, _("stopScript - cannot stop as have modal window"));
    	return 0;
    	}
    if (pConsole->mStatus.test(INEXIT)) {
		pConsole->prep_for_throw(ctx, "stopScript within onExit function");
		duk_throw(ctx);
		}
	pConsole->mStatus.set(STOPPED);	
	pConsole->clearCallbacks(); 
    if (nargs > 0){
        pConsole->m_result = duk_safe_to_string(ctx, -1);
        pConsole->m_explicitResult = true;
        duk_pop(ctx);
        }
    // no prep_for_throw here.  Is that OK for Windows?
    duk_throw(ctx);
    return 0;  //never executed but keeps compiler happy
    }

Console* getConsoleWithOptionalNameOnStack(duk_context *ctx){
    extern JavaScript_pi *pJavaScript_pi;
    duk_idx_t nargs = duk_get_top(ctx);  // number of args in call
    Console* pConsole;
    wxString consoleName;
    
    if (nargs > 0){
    	consoleName = duk_require_string(ctx, 0);
        duk_pop(ctx);
        pConsole = findConsoleByName(consoleName);
        if (!pConsole) throwErrorByCtx(ctx, "No console with name " + consoleName);
        }
    else pConsole = findConsoleByCtx(ctx);
    return pConsole;
    }

static duk_ret_t duk_consoleHide(duk_context *ctx) {
    // consoleHide() to hide this console
    // consoleHide(name) to hide that console
    if (duk_is_boolean(ctx, 0)){
        // old version 0.3 call
        bool which = duk_get_boolean(ctx, 0);
        duk_pop(ctx);
        Console* pConsole = findConsoleByCtx(ctx);
        if (which) pConsole->Hide();
        else pConsole->Show();
        pConsole->message(STYLE_ORANGE , "Warning - calling consoleHide with true or false deprecated");
        }
    else getConsoleWithOptionalNameOnStack(ctx)->Hide();
    return 0;
    }

static duk_ret_t duk_consoleShow(duk_context *ctx) {
    // consoleShow() to show this console
    // consoleShow(name) to show that console
    getConsoleWithOptionalNameOnStack(ctx)->Show();
    return 0;
    }
    
static duk_ret_t duk_consolePark(duk_context *ctx) {
	// park console consolePark(consolName) - if no name, park self
	Console* pConsole;
	duk_idx_t nargs = duk_get_top(ctx);  // number of args in call 
	wxString consoleName;	// console to park
	 
	if (nargs > 0) {
		consoleName = duk_require_string(ctx, 0);
		duk_pop(ctx);	// pop console name
		pConsole = findConsoleByName(consoleName);
		if (pConsole == nullptr) throwErrorByCtx(ctx, "consolPark called with non-existant console name: " + consoleName);
		}
	else pConsole = findConsoleByCtx(ctx);
	pConsole->park();
	return 0;
	}

static duk_ret_t duk_consoleName(duk_context *ctx) {
    // consoleName(newName) to rename this console
    // consoleName() no change
    // returns console name
    extern JavaScript_pi* pJavaScript_pi;
    void reviewParking();
    wxString newName, outcome;
    wxString checkConsoleName(wxString name, Console* pConsole);
    
    duk_idx_t nargs = duk_get_top(ctx);  // number of args in call
    Console* pConsole = findConsoleByCtx(ctx);
    if (nargs > 1){pConsole->prep_for_throw(ctx, "consoleName has more than 1 argument"); duk_throw(ctx);}
    if (nargs == 1){	// have proposed new name
    	newName = duk_require_string(ctx, 0);
    	duk_pop(ctx);
        outcome = checkConsoleName(newName, pConsole);
        if (outcome != "") {
		pConsole->prep_for_throw(ctx, outcome);
		duk_throw(ctx);
		}
        // OK - ready to go
		pConsole->mConsoleName = newName;
		pConsole->SetLabel(newName);
		pConsole->setConsoleMinClientSize();
		wxSize newMinSize = pConsole->GetMinSize();
		if (pConsole->m_parkedLocation.set){
			pConsole->m_parkedLocation.size.x = newMinSize.x;
			}
		if (pConsole->isParked()) pConsole->SetSize(newMinSize);	// shrink it
		reviewParking();
    	if (pJavaScript_pi->pTools != nullptr) pJavaScript_pi->pTools->setConsoleChoices();	// rebuild in tools if open
        }

    duk_push_string(ctx, pConsole->mConsoleName);
    return 1;
    }

duk_ret_t chain_script(duk_context* ctx){
    // consoleChain(fileString,  brief)
    wxString fileString, script, brief, outcome;
    bool haveBrief {false};
    Console* pConsole = findConsoleByCtx(ctx);
    duk_idx_t nargs = duk_get_top(ctx);  // number of args in call
    
    fileString = wxString(duk_require_string(ctx, 0));
    // the file string is relative - maybe. Ensure is absolute for record
    fileString = resolveFileName(fileString, pConsole, 0);
    if (nargs>1){
        duk_require_string(ctx, 1);
        brief = wxString(duk_require_string(ctx, 1));
        haveBrief = true;
        duk_pop(ctx);
        }
    duk_pop(ctx);
    
    outcome = getTextFile(fileString, &script, 10);
    if(outcome != wxEmptyString) {
		pConsole->prep_for_throw(ctx, "Chain script - link invalid " + outcome);
		duk_throw(ctx);
		}
    pConsole->m_Script->SetValue(script);
    pConsole->m_fileStringBox->SetValue(fileString);
    pConsole->auto_run->Show();
    pConsole->auto_run->SetValue(false);
    if (haveBrief){
        pConsole->mBrief.theBrief = brief;
        pConsole->mBrief.hasBrief = true;
        }
    else pConsole->mBrief.hasBrief = false;
    // ready to go
    pConsole->m_result = wxEmptyString;
    pConsole->m_explicitResult = true;
    pConsole->mStatus.set(TOCHAIN);
    duk_throw(ctx); // terminates this script.
    return 0;   // this to keep compiler happy
    }

static duk_ret_t duk_getBrief(duk_context *ctx) {
    // get any brief left for this script
    extern JavaScript_pi *pJavaScript_pi;
    Console *pConsole = findConsoleByCtx(ctx);
    if (pConsole->mBrief.hasBrief){
    	duk_push_string(ctx, pConsole->mBrief.theBrief);
   		pConsole->mBrief.hasBrief = false;	// only provide once
    	}
    else {
    	pConsole->prep_for_throw(ctx, _("getBrief found no brief"));
		duk_throw(ctx);
    	}
    return 1;
    }

static duk_ret_t duk_onExit(duk_context *ctx){
    // set an onExit handler
    extern JavaScript_pi *pJavaScript_pi;
    Console *pConsole = findConsoleByCtx(ctx);
    if (pConsole->mStatus.test(INEXIT)) {
		pConsole->prep_for_throw(ctx, "onExit within onExit function");
		duk_throw(ctx);
		}
	if (duk_get_top(ctx) > 0 && !duk_is_callable(ctx, 0)) {
		pConsole->prep_for_throw(ctx, "onExit requires a handler");
		duk_throw(ctx);
		}
    pConsole->m_exitHandler = duk_get_heapptr(ctx, 0);
    duk_pop(ctx);
    return 0;
    }
    
static duk_ret_t duk_copy(duk_context *ctx){
	// copy arg to clipboard
	Console *pConsole = findConsoleByCtx(ctx);
	if (!duk_is_string(ctx, 0)) {
		pConsole->prep_for_throw(ctx, "copyToClip requires string");
		duk_throw(ctx);
		}
	if (!wxTheClipboard->Open()) {
		pConsole->prep_for_throw(ctx, "copyToClip clipboard is busy");
		duk_throw(ctx);
		}
	wxString data = duk_require_string(ctx, 0);
	data = JScleanOutput(data);
	SUBDEGREE(data, PSEUDODEGREE, DEGREE);
//	data.Replace(PSEUDODEGREE, DEGREE, true);	// internally, we are using DEGREE to represent degree - convert any back
	wxTheClipboard->SetData(new wxTextDataObject(data));
	wxTheClipboard->Close();		
	return 0;
	}
	
static duk_ret_t duk_paste(duk_context *ctx){
	// get string from clipboard
	wxString getClipboardString(Console* pConsole);
	Console *pConsole = findConsoleByCtx(ctx);
	duk_push_string(ctx, getClipboardString(pConsole));
	return 1;
	}
	
static duk_ret_t duk_execute(duk_context *ctx){
	// execute(command string, env, errorOption);  returns output
	wxString command;
	wxArrayString output;
	wxArrayString errors;
	bool ignoreErrors {false};

	int flags = 0;
	wxExecuteEnv execEnv;	// execution environment variable
	execEnv.cwd = pJavaScript_pi->mCurrentDirectory;	// default to plugin current directory
	size_t i;
	
	duk_idx_t nargs = duk_get_top(ctx);  // number of args in call
	command = duk_require_string(ctx, 0);
	duk_idx_t env_obj_idx {1};	// where the env object is if present
	if(duk_is_object_coercible(ctx, env_obj_idx)){	// yes - given environment variables
		wxArrayString keys;
		keys.Add("PATH");
		keys.Add("PWD");
		keys.Add("SHELL");
		for (i = 0; i < keys.GetCount(); i++){
			wxString key = keys[i];
			duk_push_string(ctx, key);
			bool exists = duk_has_prop(ctx, env_obj_idx);
			duk_pop(ctx);			
			if (exists) {
				duk_get_prop_string(ctx, env_obj_idx, key);
				wxString value = duk_require_string(ctx, -1);
				if (key == "PWD") execEnv.cwd = value;
				else execEnv.env[key] = value;
				duk_pop(ctx);
				}
			} 	
	 	}
	 	
	 if (nargs >= 3) ignoreErrors = duk_require_boolean(ctx, 2);		
	duk_pop_n(ctx, nargs);
	
	long pid = wxExecute(command, output, errors, flags, &execEnv);

	wxString resultString = wxEmptyString;
	for (i = 0; i < output.GetCount(); i++) {
		if (i > 0) resultString += "\n";
		resultString += output.Item(i);
		}
	wxString errorString = wxEmptyString;
	for (i = 0; i < errors.GetCount(); i++){
		if (i > 0) errorString += "\n";
		errorString += errors.Item(i);
		}		
	duk_push_object(ctx);	// to be the result
		duk_push_string(ctx, resultString);
		duk_put_prop_literal(ctx, -2, "stdout");
		duk_push_string(ctx, errorString);
		duk_put_prop_literal(ctx, -2, "stderr");

	if (!ignoreErrors) {	// deal with any errors here
		if (pid != 0){	// there was an error
			wxString errorMessage;
			if (pid < 0) errorMessage = "execute unable to launch process";
			else errorMessage = "execute " + errorString.c_str();
			duk_push_error_object(ctx, DUK_ERR_TYPE_ERROR, errorMessage);
			duk_throw(ctx);
			}		
		}
	else {
		duk_push_int(ctx, pid);
		duk_put_prop_literal(ctx, -2, "errorCode");
		}
	return 1;		
	}

static duk_ret_t duk_get_fileString(duk_context *ctx){	// file dialogue to get file string
	wxString resolveFileName(wxString inputName, Console* pConsole, int mode);
    Console *pConsole = findConsoleByCtx(ctx);
	duk_idx_t nargs = duk_get_top(ctx);  // number of args in call
	if ((nargs < 1) || (nargs > 2)){
		pConsole->prep_for_throw(pConsole->mpCtx, "getFileString requires 1 or 2 arguments");
		duk_throw(pConsole->mpCtx);
		}
	wxString file = duk_require_string(ctx, 0);
	int mode = 0;
	if (nargs > 1) mode = duk_require_int(ctx, 1);
	duk_pop_n(ctx, nargs);
	wxString resolved = resolveFileName(file, pConsole, mode);
	duk_push_string(ctx,resolved);
	return 1;
	}
	
int findFileIndex(Console *pConsole, int id, bool finalising = false){
	// given id, return index of entry in vector
	int index;
	int count = pConsole->m_wxFileFcbs.size();
	for (index = 0; index < count; index ++){
		if (pConsole->m_wxFileFcbs[index].id == id) return index;
		}
	if (finalising) return -1;
	pConsole->prep_for_throw(pConsole->mpCtx, "_wxFile failed to match id");
	duk_throw(pConsole->mpCtx);
	return 1;	// to keep compiler happy
	}
	
duk_ret_t clearFileEntry(duk_context *ctx){
	// finalise object by cleaning up.  Object on stack
	TRACE(99, wxString::Format("In _wxFile finaliser with ctx:%i", ctx));
	Console *pConsole = findConsoleByCtx(ctx);
	duk_get_prop_literal(ctx, -1, "id");
	int id = duk_get_int_default(ctx, -1, -1);	// index for this object
	TRACE(99, wxString::Format("Finaliser got id:%i", id));
	duk_pop_2(ctx);
	if (id == -1) {
		pConsole->message(STYLE_RED, "_wxFile failed to get id in finaliser");
		return 0;
		}
	int index = findFileIndex(pConsole, id, true);	// avoid throwing error in here
	TRACE(99, wxString::Format("Finaliser got index:%i", index));
	if (index < 0) {
		pConsole->message(STYLE_RED, "_wxFile entry not found in finaliser");
		return 0;
		}
	pConsole->m_wxFileFcbs[index].pFile->Flush();
	delete pConsole->m_wxFileFcbs[index].pFile;
	pConsole->m_wxFileFcbs.erase(pConsole->m_wxFileFcbs.begin() + index);
	return 0;
	}
	
static duk_ret_t _wxFile(duk_context *ctx){
/****
When called with action 0, we create a control block which we stash in the vector pConsole->m_wxFileFcbs
This includes a wxFiie object
When the JavaScript File object is destroyed, this must all be cleared down
We achieve this by setting up a finaliser 'clearFileEntry' for the JavaScript File object which was passed by its this value. 
****/
    Console *pConsole = findConsoleByCtx(ctx);
    wxString JScleanString(wxString given);
	duk_idx_t nargs = duk_get_top(ctx);  // number of args in call
	int action = duk_require_int(ctx, 0);
	switch (action){
		case 0:	{ // construct
			// call was ( 0, this, filesString, mode)
//			FileOptions options;
			std::vector<wxFile::OpenMode> openMode {wxFile::read, wxFile::write, wxFile::read_write, wxFile::write_append, wxFile::write_excl};	
			wxString fileString = duk_to_string(ctx, 2);
			int mode =  duk_require_int(ctx, 3);
			if (mode < 0 || mode > 4) {
			    pConsole->prep_for_throw(ctx, "_wxFile invalid mode");
  				duk_throw(ctx);
 			 	}
			wxString filePath = resolveFileName(fileString, pConsole,  mode);
			if (filePath == wxEmptyString) {
				pConsole->prep_for_throw(ctx, "_wxFile unable to resolve fileString " + fileString);
				duk_throw(ctx);
				}
			wxFileFcb control;
			control.pFile = new wxFile;
			bool ok;
			if (mode == 1) ok = control.pFile->Create(filePath, true);	// overwrite any existing file
			else if (mode == 4) ok = control.pFile->Create(filePath, false);	// create - file must not exist
			else ok = control.pFile->Open(filePath, openMode[mode]);
			if (!ok) {
				pConsole->prep_for_throw(ctx, wxString::Format("_wxFile unable to open file %s error %d", filePath, control.pFile->GetLastError()));
				delete control.pFile;
				duk_throw(ctx);
				}
			pConsole->m_wxFileFcbs.push_back(control);

			// set up finalisation
			duk_push_c_function(ctx, clearFileEntry, 1 /*nargs*/);
			duk_set_finalizer(ctx, 1);	// 'this' from call here
			
			duk_pop_n(ctx, nargs);	// clear call args
			duk_push_object(ctx); 	// will return the id and filePath
			duk_push_number(ctx, control.id);
			duk_put_prop_literal(ctx, -2, "id");
			duk_push_string(ctx, filePath);
			duk_put_prop_literal(ctx, -2, "filePath");
			return 1;
			}
		case 1: {	// Seek - call was (1, id, offset)
			int id = duk_require_int(ctx, 1);
			double requestedOffset = duk_require_number(ctx, 2);
			// offset could be too big to use int, so we use double but ther are hazards with thar
			// On a 64-bit signed wxFileOffset, converting its maximum value to double rounds it up to \(2^{63}\)
			// Consequently, a requested offset of exactly \(2^{63}\) passes the check, but cannot be represented by wxFileOffset.
			// Converting it to that type has undefined behaviour.
			// The upper limit must be exclusive: the double representation of INT64_MAX rounds up to \(2^{63}\), which must be rejected.
			if (!std::isfinite(requestedOffset) ||
				std::trunc(requestedOffset) != requestedOffset ||
				requestedOffset < static_cast<double>(std::numeric_limits<wxFileOffset>::min()) ||
				requestedOffset >= -static_cast<double>(std::numeric_limits<wxFileOffset>::min())){
				pConsole->prep_for_throw(ctx, "_wxFile invalid offset");
				duk_throw(ctx);
				}
				
			wxFileOffset offset = static_cast<wxFileOffset>(requestedOffset);
			duk_pop_n(ctx, nargs);	// clear call args
			wxFileFcb control = pConsole->m_wxFileFcbs[findFileIndex(pConsole, id)];
			if (offset >= 0) offset = control.pFile->Seek(offset);
			else offset = control.pFile->SeekEnd(offset);
//***
/*			
			if (!std::isfinite(requestedOffset) ||
				std::trunc(requestedOffset) != requestedOffset ||
				requestedOffset < static_cast<double>(std::numeric_limits<wxFileOffset>::min()) ||
				requestedOffset > static_cast<double>(std::numeric_limits<wxFileOffset>::max())){
				pConsole->prep_for_throw(ctx, "_wxFile invalid offset");
				duk_throw(ctx);
				}
			wxFileOffset offset = static_cast<wxFileOffset>(requestedOffset);
			duk_pop_n(ctx, nargs);	// clear call args
			wxFileFcb control = pConsole->m_wxFileFcbs[findFileIndex(pConsole, id)];
			if (offset >= 0) offset =  control.pFile->Seek(offset);
			else offset =  control.pFile->SeekEnd();
*/			
			
			if (offset == wxInvalidOffset) {
				pConsole->prep_for_throw(ctx, "_wxFile invalid offset");
				duk_throw(ctx);
				}
			duk_push_number(ctx, static_cast<double>(offset));	// to handle 64-bit offset
			return 1;
			}
		case 2: {	// return current offset - call was (2, id)
			int id = duk_require_int(ctx, 1);
			duk_pop_n(ctx, nargs);	// clear call args
			wxFileFcb control = pConsole->m_wxFileFcbs[findFileIndex(pConsole, id)];
			wxFileOffset offset = control.pFile->Tell();
			if (offset == wxInvalidOffset) {
				pConsole->prep_for_throw(ctx, "_wxFile invalid offset");
				duk_throw(ctx);
				}
			duk_push_number(ctx, static_cast<double>(offset));	// to handle 64-bit offset
			return 1;
			}
		case 3: {	// check for eof - call was (3, id)
			int id = duk_require_int(ctx, 1);
			duk_pop_n(ctx, nargs);	// clear call args
			wxFileFcb control = pConsole->m_wxFileFcbs[findFileIndex(pConsole, id)];
			duk_push_boolean(ctx, control.pFile->Eof());
			return 1;
			}
		case 4: { // getAllText  call was (4, id)
			int id = duk_require_int(ctx, 1);
			duk_pop_n(ctx, nargs);	// clear call args
			wxFileFcb control = pConsole->m_wxFileFcbs[findFileIndex(pConsole, id)];
			wxString data;
			bool ok = control.pFile->ReadAll(&data);
			if (!ok) {
				pConsole->prep_for_throw(ctx, "_wxFile unable to read all text");
				duk_throw(ctx);
				}
			data = JScleanString(data);
			duk_push_string(ctx, data);
			return 1;
			}
		case 5:	// get text
		case 6:	// get bytes
			{ // call was (5|6, id, number)
			if (nargs < 3) {
				pConsole->prep_for_throw(ctx, "_wxFile get no count");
				duk_throw(ctx);
				}
			int id = duk_require_int(ctx, 1);
			size_t count = duk_require_uint(ctx, 2);
			duk_pop_n(ctx, nargs);	// clear call args
			wxFileFcb control = pConsole->m_wxFileFcbs[findFileIndex(pConsole, id)];
			if ((count < 1) || (count > 1000000)){
				pConsole->prep_for_throw(ctx, "_wxFile get invalid count");
				duk_throw(ctx);
				}
			void* p = duk_push_dynamic_buffer(ctx, count);
			size_t got = control.pFile->Read(p, count);
			if (got == wxInvalidOffset) {
				pConsole->prep_for_throw(ctx, "_wxFile get invalid start with count");
				duk_throw(ctx);
				}
			if (got < count) duk_resize_buffer(ctx,-1, got);
			if (action == 5){
				duk_buffer_to_string(ctx, -1);
				wxString data = duk_require_string(ctx, -1);
				duk_pop(ctx);
				data = JScleanString(data);
				duk_push_string(ctx, data);
				}
			else duk_push_buffer_object(ctx, -1, 0, got, DUK_BUFOBJ_UINT8ARRAY);
			return 1;
			}			
		case 7: // write text
			{ // call was (7, id, string)
			int id = duk_require_int(ctx, 1);
			wxString data = duk_require_string(ctx, 2);
			duk_pop_n(ctx, nargs);	// clear call args
			data = JScleanOutput(data);
			wxFileFcb control = pConsole->m_wxFileFcbs[findFileIndex(pConsole, id)];
			bool OK = control.pFile->Write(data);
			duk_push_boolean(ctx, OK);
			return 1;
			}
		case 8:	//write bytes
			{ // call was 8, id, data)
			int id = duk_require_int(ctx, 1);
			size_t bufferSize;
			void* ptr = duk_get_buffer_data(ctx, 2, &bufferSize);	// get data
			TRACE(100, wxString::Format("Write buffer size:%zu", bufferSize));
			wxFileFcb control = pConsole->m_wxFileFcbs[findFileIndex(pConsole, id)];
			if (bufferSize < 1) {
				pConsole->prep_for_throw(ctx, "_wxFile write invalid data length");
				duk_throw(ctx);
				}
			size_t wrote = control.pFile->Write(ptr, bufferSize);
			if (wrote != bufferSize) {
				pConsole->prep_for_throw(ctx, "_wxFile write wrong length");
				duk_throw(ctx);
				}
			duk_pop_n(ctx, nargs);	// clear call args
			return 0;
			}
		case -1: { // return file Length  call was (-1, id)
			int id = duk_require_int(ctx, 1);
			duk_pop_n(ctx, nargs);	// clear call args
			wxFileFcb control = pConsole->m_wxFileFcbs[findFileIndex(pConsole, id)];
			duk_push_number(ctx, static_cast<double>(control.pFile->Length()));	// to handle 64-bit offset
//***			duk_push_int(ctx, control.pFile->Length());
			return 1;
			}						
		default:
			pConsole->prep_for_throw(ctx, "_wxFile invalid action");
			duk_throw(ctx);
		}
	
	duk_pop_n(ctx, nargs);
	duk_push_number(ctx, nargs);
	return 1;
	}
	

#if DUK_DUMP

static duk_ret_t duk_mainThread(duk_context *ctx){ // check if in main thread
    duk_push_boolean(ctx, wxThread::IsMain());
    return 1;
    
    }
static duk_ret_t jstest(duk_context *ctx){  // for testing when in harness
    int a = duk_get_int(ctx, 0);
    int b = duk_get_int(ctx, 1);
    if ((a == b) && (a > 0)){
        duk_push_error_object(ctx, DUK_ERR_TYPE_ERROR, _("the arguments match - duk_throw"));
        duk_throw(ctx);
        }
    else if ((a == b) && (a == 0)) {
        Console *pConsole = findConsoleByCtx(ctx);
    	pConsole->prep_for_throw(ctx, "the arguments are both zero - prep_for_throw");
    	duk_throw(ctx);
    	}
    duk_push_int(ctx, a + b);
    return 1;
    }

static duk_ret_t dukDump(duk_context *ctx){  // for testing when in harness
    Console *pConsole = findConsoleByCtx(ctx);
    duk_push_string(ctx, pConsole->dukDump());
    return 1;
    }

static duk_ret_t consoleDump(duk_context *ctx){  // dumps useful stuff from the console structure
    Console *pConsole = findConsoleByCtx(ctx);
    duk_push_string(ctx, pConsole->consoleDump());
    return 1;
    }
#endif

// following needed later for safe decoding of JSON string
typedef struct {
	wxString jsonString;
	} json_safe_args;	
duk_ret_t safe_decode_JSON(duk_context *ctx, void *udata) {	// function for safe call to decode JSON
		json_safe_args *args = (json_safe_args *) udata;
		duk_push_string(ctx, args->jsonString);	// push the JSON string being the remembred value
	    duk_json_decode(ctx, -1);	// recover original object - might have invalid JSON
	    return 1;	// returns with decoded object on stack if OK
		}
		
void onCloseButtonGuts(duk_context *ctx, bool persistant){
	duk_idx_t nargs = duk_get_top(ctx);  // number of args in call
    Console *pConsole = findConsoleByCtx(ctx);
	if ((nargs == 1) && duk_is_callable(ctx, 0)){	// setting up a callback
		if (pConsole->mStatus.test(INEXIT)){
        	throwErrorByCtx(ctx, "onClose within onExit");
        	}
        std::shared_ptr<callbackEntry> pEntry = pConsole->newCallbackEntry(CB_CLOSE);
        pEntry->persistant = persistant;
        pEntry->func_heapptr = duk_get_heapptr(ctx, 0);
		duk_pop(ctx);
		duk_push_int(ctx,pEntry->id);
		pConsole->mWaitingCached = false;
		}
	else cancelCallbackPerCtx(ctx, pConsole, CB_CLOSE, "onClose");
	return;
	}

duk_ret_t duk_onCloseButton(duk_context *ctx){
	onCloseButtonGuts(ctx, false);
	return 1;
	}
	
duk_ret_t duk_onAllCloseButton(duk_context *ctx){
	onCloseButtonGuts(ctx, true);
	return 1;
	}

static duk_ret_t cleanString(duk_context *ctx){
	// string = cleanString(string)
	wxString JScleanString(wxString given);
	wxString string = duk_require_string(ctx, 0);
	duk_pop(ctx);
	duk_push_string(ctx, JScleanString(string));
	return 1;
	}
		
static duk_ret_t NMEAchecksum(duk_context *ctx){
	// checkChars = NMEAchecksum(sentence)
	wxString NMEAchecksum(wxString sentence);	
	wxString sentence = duk_require_string(ctx, 0);
	duk_pop(ctx);
	duk_push_string(ctx, NMEAchecksum(sentence));
	return 1;
	}

static duk_ret_t keyboardState(duk_context *ctx){
	// state = keyboardState();
	bool IsModifierDown(int key);
	
    duk_push_object(ctx);
    
	duk_push_boolean(ctx, IsModifierDown(JS_KEY_SHIFT));
	duk_put_prop_literal(ctx, -2, "shift");
	
	duk_push_boolean(ctx, IsModifierDown(JS_KEY_CONTROL));
	duk_put_prop_literal(ctx, -2, "control");
	
	duk_push_boolean(ctx, IsModifierDown(JS_KEY_OPTION));
	duk_put_prop_literal(ctx, -2, "option");
	
	duk_push_boolean(ctx, IsModifierDown(JS_KEY_MENU));
	duk_put_prop_literal(ctx, -2, "menu"); 
	       
    return 1;
    }
    
static duk_ret_t onSocketEvent(duk_context *ctx){ 
	// returns result on duktape stack
	duk_idx_t nargs = duk_get_top(ctx);   // number of arguments in call
	Console* pConsole = findConsoleByCtx(ctx);
	if (nargs > 3) throwErrorByCtx(ctx, "onSocketEvent has too many arguments");
	if ((nargs >= 2) && duk_is_callable(ctx, 0)){
		// id = onSocketEvent(handler, port)
		if (pConsole->mStatus.test(INEXIT)){		
        	throwErrorByCtx(ctx, "onSocketEvent within onExit");
        	}
        int port = duk_require_int(ctx, 1);
		if ((port < 1 || port > 65535)){
			throwErrorByCtx(ctx, "onSocketEvent invalid port number");
			}
		int pollInterval = 500;	//polling interval in msec
		if (nargs == 3){
			pollInterval = duk_require_int(ctx, 2);	
			if (pollInterval <= 0) {
		 	  	throwErrorByCtx(ctx, "Invalid polling interval");
 				}
    		}
        std::shared_ptr<callbackEntry> pEntry = pConsole->newCallbackEntry(CB_SOCKET);
        pEntry->persistant = true;
		pEntry->func_heapptr = duk_get_heapptr(ctx, 0);
		duk_pop_n(ctx, nargs);
		wxIPV4address addr;
		addr.AnyAddress();
		addr.Service(port);
		pEntry->datagram.lastSender.Clear();
		pEntry->datagram.socket = make_unique<wxDatagramSocket>(
			addr,
			wxSOCKET_NOWAIT |
			wxSOCKET_REUSEADDR |
			wxSOCKET_BROADCAST);
		if (!pEntry->datagram.socket->IsOk()){
			pConsole->mCallbacks.pop_back(); // don't need this anymore
			throwErrorByCtx(ctx, wxString::Format("onSocketEvent failed to create socket on port %d", port));
			}
		pEntry->timer = make_shared<wxTimer>();
		pEntry->id = pEntry->timer->GetId();
		pEntry->timer->Bind(wxEVT_TIMER, &Console::PollSocket, pConsole);
		bool ok = pEntry->timer->Start(pollInterval, wxTIMER_CONTINUOUS);
		if (!ok) {
			pConsole->mCallbacks.pop_back(); // don't need this anymore
			throwErrorByCtx(ctx, "On socket event unable to start polling");
    		}
		duk_push_int(ctx, pEntry->id);
		pConsole->mWaitingCached = false;
	    }
	else cancelCallbackPerCtx(ctx, pConsole, CB_SOCKET, "onSocketEvent");
	return 1;
	};
	
static duk_ret_t socketSend(duk_context *ctx){ 
	// socketSend(id, data [, port, address]);
	duk_idx_t nargs = duk_get_top(ctx);   // number of arguments in call
	Console* pConsole = findConsoleByCtx(ctx);
	if (nargs < 2 || nargs > 4) THROWCONSOLE("socketSend requires 2 to 4 arguments");
	callbackID id =  duk_require_int(ctx, 0);
	std::shared_ptr<callbackEntry> pEntry = pConsole->getCallbackEntry(id, false);
	if (!pEntry || (pEntry->type != CB_SOCKET) || !pEntry->datagram.socket) THROWCONSOLE(wxString::Format("socketSend - %d not valid socket id", id));
	wxIPV4address addr;
	bool OK;
	if (nargs == 2){ // reply
		if (pEntry->datagram.lastSender.IPAddress().IsEmpty()){
			THROWCONSOLE("socketSend - nothing to reply to");
			}
		addr = pEntry->datagram.lastSender;
		}
	else if (nargs >= 3){
		unsigned int port = duk_require_int(ctx, 2);
		if ((port < 1 || port > 65535)){
			throwErrorByCtx(ctx, "onSocketEvent invalid port number");
			}
		OK = addr.Service(port);	// port specified
		if (!OK) THROWCONSOLE(wxString::Format("socketSend - invalid port %u", port));
		addr.Hostname("127.0.0.1");
		}	
	if (nargs >= 4){
		wxString host = duk_require_string(ctx, 3);
		OK = addr.Hostname(host);	// address specified
		if (!OK) THROWCONSOLE(wxString::Format("socketSend - invalid host %s", host));	
		}
	TRACE(9876, wxString::Format("socketSend nargs:%d service:%d address:%s", nargs, addr.Service(),addr.IPAddress()));
	if (!duk_is_string(ctx, 1) && !duk_is_buffer_data(ctx, 1))
		duk_error(ctx, DUK_ERR_TYPE_ERROR, "socketSend: payload must be a string or buffer");
	if (duk_is_string(ctx, 1)){
		wxString text = duk_require_string(ctx, 1);
		wxCharBuffer buf = text.ToUTF8();
		size_t length = buf.length();
		if (length > 512) THROWCONSOLE(wxString::Format("socketSend - UTF8 message length %zu exceeds maximum 512", length));	
	
		TRACE(12345, wxString::Format("Will send text: %s with count of %zu", text, buf.length()));
		pEntry->datagram.socket->SendTo(addr, buf.data(), buf.length());
		}
	else if (duk_is_buffer_data(ctx, 1)){	// We have buffer - assume with CBOR data and flag it as such
		duk_size_t length;
		void* data = duk_get_buffer_data(ctx, 1, &length);
		if (length == 0){ 	// nothing to send
			duk_pop_n(ctx, nargs);
			duk_push_number(ctx, 0);
			return 1;
			 }
		if (length > 512) THROWCONSOLE(wxString::Format("socketSend - buffer length %zu exceeds maximum 512", length));	
		wxMemoryBuffer framed;
		framed.AppendByte(MAGIC_CBOR);
		framed.AppendData(data, static_cast<size_t>(length));
		TRACE(12345, wxString::Format("Will send CBOR data with count of %zu", framed.GetDataLen()));
		pEntry->datagram.socket->SendTo(addr, framed.GetData(), framed.GetDataLen());
		}
	if (pEntry->datagram.socket->Error()){
		wxSocketError errorCode = pEntry->datagram.socket->LastError();	
		THROWCONSOLE(wxString::Format("socketSend failed with error %d", errorCode));
		}
	wxUint32 sentCount = pEntry->datagram.socket->LastWriteCount();
	duk_pop_n(ctx, nargs);
	duk_push_number(ctx, sentCount);
	return 1;
	}
	
static duk_ret_t collectGarbage(duk_context *ctx){
	duk_gc(ctx, DUK_GC_COMPACT);
	return 0;
	}
	   
void duk_extensions_init(duk_context *ctx, Console* pConsole) {
    duk_idx_t duk_push_c_function(duk_context *ctx, duk_c_function func, duk_idx_t nargs);

    duk_push_global_object(ctx);
    
    duk_push_string(ctx, "print");
    duk_push_c_function(ctx, duk_print, DUK_VARARGS /*variable number of arguments*/);
    duk_def_prop(ctx, -3, DUK_DEFPROP_HAVE_VALUE | DUK_DEFPROP_SET_WRITABLE | DUK_DEFPROP_SET_CONFIGURABLE);
    
    duk_push_string(ctx, "printRed");
    duk_push_c_function(ctx, duk_print_red, DUK_VARARGS /*variable number of arguments*/);
    duk_def_prop(ctx, -3, DUK_DEFPROP_HAVE_VALUE | DUK_DEFPROP_SET_WRITABLE | DUK_DEFPROP_SET_CONFIGURABLE);
    
    duk_push_string(ctx, "printOrange");
    duk_push_c_function(ctx, duk_print_orange, DUK_VARARGS /*variable number of arguments*/);
    duk_def_prop(ctx, -3, DUK_DEFPROP_HAVE_VALUE | DUK_DEFPROP_SET_WRITABLE | DUK_DEFPROP_SET_CONFIGURABLE);

    duk_push_string(ctx, "printGreen");
    duk_push_c_function(ctx, duk_print_green, DUK_VARARGS /*variable number of arguments*/);
    duk_def_prop(ctx, -3, DUK_DEFPROP_HAVE_VALUE | DUK_DEFPROP_SET_WRITABLE | DUK_DEFPROP_SET_CONFIGURABLE);

    duk_push_string(ctx, "printBlue");
    duk_push_c_function(ctx, duk_print_blue, DUK_VARARGS /*variable number of arguments*/);
    duk_def_prop(ctx, -3, DUK_DEFPROP_HAVE_VALUE | DUK_DEFPROP_SET_WRITABLE | DUK_DEFPROP_SET_CONFIGURABLE);

#if 0
    duk_push_string(ctx, "printBold");
    duk_push_c_function(ctx, duk_print_bold, DUK_VARARGS /*variable number of arguments*/);
    duk_def_prop(ctx, -3, DUK_DEFPROP_HAVE_VALUE | DUK_DEFPROP_SET_WRITABLE | DUK_DEFPROP_SET_CONFIGURABLE);
#endif
    
    duk_push_string(ctx, "printUnderlined");
    duk_push_c_function(ctx, duk_print_ul, DUK_VARARGS /*variable number of arguments*/);
    duk_def_prop(ctx, -3, DUK_DEFPROP_HAVE_VALUE | DUK_DEFPROP_SET_WRITABLE | DUK_DEFPROP_SET_CONFIGURABLE);
    
    duk_push_string(ctx, "printLog");
    duk_push_c_function(ctx, duk_log, DUK_VARARGS /*variable number of arguments*/);
    duk_def_prop(ctx, -3, DUK_DEFPROP_HAVE_VALUE | DUK_DEFPROP_SET_WRITABLE | DUK_DEFPROP_SET_CONFIGURABLE);
    
     duk_push_string(ctx, "argsToString");
    duk_push_c_function(ctx, argsToString, DUK_VARARGS /*variable number of arguments*/);
    duk_def_prop(ctx, -3, DUK_DEFPROP_HAVE_VALUE | DUK_DEFPROP_SET_WRITABLE | DUK_DEFPROP_SET_CONFIGURABLE);

    duk_push_string(ctx, "alert");
    duk_push_c_function(ctx, duk_alert, DUK_VARARGS /*variable number of arguments*/);
    duk_def_prop(ctx, -3, DUK_DEFPROP_HAVE_VALUE | DUK_DEFPROP_SET_WRITABLE | DUK_DEFPROP_SET_CONFIGURABLE);
    
    duk_push_string(ctx, "messageBox");
    duk_push_c_function(ctx, duk_message, DUK_VARARGS /*variable number of arguments*/);
    duk_def_prop(ctx, -3, DUK_DEFPROP_HAVE_VALUE | DUK_DEFPROP_SET_WRITABLE | DUK_DEFPROP_SET_CONFIGURABLE);
    
    duk_push_string(ctx, "scriptResult");
    duk_push_c_function(ctx, duk_result, DUK_VARARGS /*variable number of arguments*/);
    duk_def_prop(ctx, -3, DUK_DEFPROP_HAVE_VALUE | DUK_DEFPROP_SET_WRITABLE | DUK_DEFPROP_SET_CONFIGURABLE);
    
    duk_push_string(ctx, "NMEA0183checksum");
    duk_push_c_function(ctx, NMEAchecksum, 1);
    duk_def_prop(ctx, -3, DUK_DEFPROP_HAVE_VALUE | DUK_DEFPROP_SET_WRITABLE | DUK_DEFPROP_SET_CONFIGURABLE);
    
    duk_push_string(ctx, "onSeconds");
    duk_push_c_function(ctx, onSeconds, DUK_VARARGS);
    duk_def_prop(ctx, -3, DUK_DEFPROP_HAVE_VALUE | DUK_DEFPROP_SET_WRITABLE | DUK_DEFPROP_SET_CONFIGURABLE);
    
    duk_push_string(ctx, "onAllSeconds");
    duk_push_c_function(ctx, onAllSeconds, DUK_VARARGS);
    duk_def_prop(ctx, -3, DUK_DEFPROP_HAVE_VALUE | DUK_DEFPROP_SET_WRITABLE | DUK_DEFPROP_SET_CONFIGURABLE);

    duk_push_string(ctx, "onDialogue");
    duk_ret_t duk_dialog(duk_context *ctx);
    duk_push_c_function(ctx, duk_dialog, DUK_VARARGS /* arguments*/);
    duk_def_prop(ctx, -3, DUK_DEFPROP_HAVE_VALUE | DUK_DEFPROP_SET_WRITABLE | DUK_DEFPROP_SET_CONFIGURABLE);
    
    duk_push_string(ctx, "onAllDialogue");
    duk_ret_t duk_dialog_persist(duk_context *ctx);
    duk_push_c_function(ctx, duk_dialog_persist, DUK_VARARGS /* arguments*/);
    duk_def_prop(ctx, -3, DUK_DEFPROP_HAVE_VALUE | DUK_DEFPROP_SET_WRITABLE | DUK_DEFPROP_SET_CONFIGURABLE);
    
    duk_push_string(ctx, "modalDialogue");
    duk_ret_t duk_dialog_modal(duk_context *ctx);
    duk_push_c_function(ctx, duk_dialog_modal, 1 /* arguments*/);
    duk_def_prop(ctx, -3, DUK_DEFPROP_HAVE_VALUE | DUK_DEFPROP_SET_WRITABLE | DUK_DEFPROP_SET_CONFIGURABLE);
    
    duk_push_string(ctx, "readDialogue");
    duk_ret_t duk_read_dialog(duk_context *ctx);
    duk_push_c_function(ctx, duk_read_dialog, 1/* arguments*/);
    duk_def_prop(ctx, -3, DUK_DEFPROP_HAVE_VALUE | DUK_DEFPROP_SET_WRITABLE | DUK_DEFPROP_SET_CONFIGURABLE);    

#if 0
    duk_push_string(ctx, "format");
    duk_push_c_function(ctx, duk_format, DUK_VARARGS /*variable number of arguments*/);
    duk_def_prop(ctx, -3, DUK_DEFPROP_HAVE_VALUE | DUK_DEFPROP_SET_WRITABLE | DUK_DEFPROP_SET_CONFIGURABLE);
#endif
    
    duk_push_string(ctx, "readTextFile");
    duk_push_c_function(ctx, duk_read_text_file, 1 /* number of arguments*/);
    duk_def_prop(ctx, -3, DUK_DEFPROP_HAVE_VALUE | DUK_DEFPROP_SET_WRITABLE | DUK_DEFPROP_SET_CONFIGURABLE);
    
    duk_push_string(ctx, "writeTextFile");
    duk_push_c_function(ctx, duk_write_text_file, 3 /* number of arguments*/);
    duk_def_prop(ctx, -3, DUK_DEFPROP_HAVE_VALUE | DUK_DEFPROP_SET_WRITABLE | DUK_DEFPROP_SET_CONFIGURABLE);

    duk_push_string(ctx, "require");
    duk_push_c_function(ctx, duk_require, 1 /* number of arguments*/);
    duk_def_prop(ctx, -3, DUK_DEFPROP_HAVE_VALUE | DUK_DEFPROP_SET_WRITABLE | DUK_DEFPROP_SET_CONFIGURABLE);
    
    duk_push_string(ctx, "timeAlloc");
    duk_push_c_function(ctx, duk_timeAlloc, DUK_VARARGS /* variable arguments*/);
    duk_def_prop(ctx, -3, DUK_DEFPROP_HAVE_VALUE | DUK_DEFPROP_SET_WRITABLE | DUK_DEFPROP_SET_CONFIGURABLE);
    
    duk_push_string(ctx, "consoleHide");
    duk_push_c_function(ctx, duk_consoleHide, DUK_VARARGS /* variable arguments*/);
    duk_def_prop(ctx, -3, DUK_DEFPROP_HAVE_VALUE | DUK_DEFPROP_SET_WRITABLE | DUK_DEFPROP_SET_CONFIGURABLE);
    
    duk_push_string(ctx, "consoleShow");
    duk_push_c_function(ctx, duk_consoleShow, DUK_VARARGS /* variable arguments*/);
    duk_def_prop(ctx, -3, DUK_DEFPROP_HAVE_VALUE | DUK_DEFPROP_SET_WRITABLE | DUK_DEFPROP_SET_CONFIGURABLE);

	duk_push_string(ctx, "consoleName");
    duk_push_c_function(ctx, duk_consoleName, DUK_VARARGS /* variable arguments*/);
    duk_def_prop(ctx, -3, DUK_DEFPROP_HAVE_VALUE | DUK_DEFPROP_SET_WRITABLE | DUK_DEFPROP_SET_CONFIGURABLE);
    
    duk_push_string(ctx, "consolePark");
    duk_push_c_function(ctx, duk_consolePark, DUK_VARARGS /* variable arguments*/);
    duk_def_prop(ctx, -3, DUK_DEFPROP_HAVE_VALUE | DUK_DEFPROP_SET_WRITABLE | DUK_DEFPROP_SET_CONFIGURABLE);
    
    duk_push_string(ctx, "stopScript");
    duk_push_c_function(ctx, duk_stopScript , DUK_VARARGS /* arguments*/);
    duk_def_prop(ctx, -3, DUK_DEFPROP_HAVE_VALUE | DUK_DEFPROP_SET_WRITABLE | DUK_DEFPROP_SET_CONFIGURABLE);
    
    duk_push_string(ctx, "chainScript");
    duk_push_c_function(ctx, chain_script, DUK_VARARGS /* arguments*/);
    duk_def_prop(ctx, -3, DUK_DEFPROP_HAVE_VALUE | DUK_DEFPROP_SET_WRITABLE | DUK_DEFPROP_SET_CONFIGURABLE);
    
    duk_push_string(ctx, "getBrief");
    duk_push_c_function(ctx, duk_getBrief , 0 /* arguments*/);
    duk_def_prop(ctx, -3, DUK_DEFPROP_HAVE_VALUE | DUK_DEFPROP_SET_WRITABLE | DUK_DEFPROP_SET_CONFIGURABLE);
    
    duk_push_string(ctx, "onExit");
    duk_push_c_function(ctx, duk_onExit , 1 /* arguments*/);
    duk_def_prop(ctx, -3, DUK_DEFPROP_HAVE_VALUE | DUK_DEFPROP_SET_WRITABLE | DUK_DEFPROP_SET_CONFIGURABLE);
    
    duk_push_string(ctx, "toClipboard");
    duk_push_c_function(ctx, duk_copy, 1 /* arguments*/);
    duk_def_prop(ctx, -3, DUK_DEFPROP_HAVE_VALUE | DUK_DEFPROP_SET_WRITABLE | DUK_DEFPROP_SET_CONFIGURABLE);

    duk_push_string(ctx, "fromClipboard");
    duk_push_c_function(ctx, duk_paste, 0 /* arguments*/);
    duk_def_prop(ctx, -3, DUK_DEFPROP_HAVE_VALUE | DUK_DEFPROP_SET_WRITABLE | DUK_DEFPROP_SET_CONFIGURABLE);
    
    duk_push_string(ctx, "execute");
    duk_push_c_function(ctx, duk_execute, DUK_VARARGS /* variable arguments*/);
    duk_def_prop(ctx, -3, DUK_DEFPROP_HAVE_VALUE | DUK_DEFPROP_SET_WRITABLE | DUK_DEFPROP_SET_CONFIGURABLE);
    
    duk_push_string(ctx, "getFileString");
    duk_push_c_function(ctx, duk_get_fileString, DUK_VARARGS /* variable arguments*/);
    duk_def_prop(ctx, -3, DUK_DEFPROP_HAVE_VALUE | DUK_DEFPROP_SET_WRITABLE | DUK_DEFPROP_SET_CONFIGURABLE); 
    
    duk_push_string(ctx, "_wxFile");
    duk_push_c_function(ctx, _wxFile, DUK_VARARGS /* variable arguments*/);
    duk_def_prop(ctx, -3, DUK_DEFPROP_HAVE_VALUE | DUK_DEFPROP_SET_WRITABLE | DUK_DEFPROP_SET_CONFIGURABLE);
    
    duk_push_string(ctx, "onCloseButton");
    duk_push_c_function(ctx, duk_onCloseButton, DUK_VARARGS /* variable arguments*/);
    duk_def_prop(ctx, -3, DUK_DEFPROP_HAVE_VALUE | DUK_DEFPROP_SET_WRITABLE | DUK_DEFPROP_SET_CONFIGURABLE);
    
    duk_push_string(ctx, "onAllCloseButton");
    duk_push_c_function(ctx, duk_onAllCloseButton, DUK_VARARGS /* variable arguments*/);
    duk_def_prop(ctx, -3, DUK_DEFPROP_HAVE_VALUE | DUK_DEFPROP_SET_WRITABLE | DUK_DEFPROP_SET_CONFIGURABLE);
    
    duk_push_string(ctx, "cleanString");
    duk_push_c_function(ctx, cleanString, 1);
    duk_def_prop(ctx, -3, DUK_DEFPROP_HAVE_VALUE | DUK_DEFPROP_SET_WRITABLE | DUK_DEFPROP_SET_CONFIGURABLE);
    
    duk_push_string(ctx, "keyboardState");
    duk_push_c_function(ctx, keyboardState, 0);	// no args
    duk_def_prop(ctx, -3, DUK_DEFPROP_HAVE_VALUE | DUK_DEFPROP_SET_WRITABLE | DUK_DEFPROP_SET_CONFIGURABLE);
    
    duk_push_string(ctx, "onSocketEvent");
    duk_push_c_function(ctx, onSocketEvent, DUK_VARARGS /* variable arguments*/);
    duk_def_prop(ctx, -3, DUK_DEFPROP_HAVE_VALUE | DUK_DEFPROP_SET_WRITABLE | DUK_DEFPROP_SET_CONFIGURABLE);
    
    duk_push_string(ctx, "socketSend");
    duk_push_c_function(ctx, socketSend, DUK_VARARGS /* variable arguments*/);
    duk_def_prop(ctx, -3, DUK_DEFPROP_HAVE_VALUE | DUK_DEFPROP_SET_WRITABLE | DUK_DEFPROP_SET_CONFIGURABLE);
    
    duk_push_string(ctx, "collectGarbage");
    duk_push_c_function(ctx, collectGarbage, 0 /* arguments*/);
    duk_def_prop(ctx, -3, DUK_DEFPROP_HAVE_VALUE | DUK_DEFPROP_SET_WRITABLE | DUK_DEFPROP_SET_CONFIGURABLE);

       
	// set up the _remember variable
	// the JSON string could be invalid - need to catch any error	
    json_safe_args args;
    duk_int_t rc;
    args.jsonString = pConsole->m_remembered;
    rc  = duk_safe_call(ctx, safe_decode_JSON, (void *) &args, 0 /*nargs*/, 1 /*nrets*/);
    if (rc != DUK_EXEC_SUCCESS) {	// JSON decode error
    	duk_pop(ctx);	// pop off invalid JSON result
    	duk_push_undefined(ctx);	// replace with undefined
    	if (pConsole->m_remembered != wxEmptyString){// this was a real error in the JSON}
    		pConsole->message(STYLE_ORANGE, "_remember saved value invalid JSON - have set to undefined");
    		}
    	}	
	duk_push_string(ctx, "_remember");
	duk_swap_top(ctx, -2);		
	duk_def_prop(ctx, -3, DUK_DEFPROP_SET_WRITABLE | DUK_DEFPROP_HAVE_VALUE);
	
	// set up the _versionControl variable
	// the JSON string could be invalid - need to catch any error	
    args.jsonString = pConsole->m_versionControl;
    rc = duk_safe_call(ctx, safe_decode_JSON, (void *) &args, 0 /*nargs*/, 1 /*nrets*/);
    if (rc != DUK_EXEC_SUCCESS) {	// JSON decode error
    	duk_pop(ctx);	// pop off invalid JSON result
    	duk_push_undefined(ctx);	// replace with undefined
    	if (pConsole->m_versionControl != wxEmptyString){// this was a real error in the JSON}
    		pConsole->message(STYLE_ORANGE, "_versionControl saved value invalid JSON - have set to undefined");
    		}
    	}	
	duk_push_string(ctx, "_versionControl");
	duk_swap_top(ctx, -2);		
	duk_def_prop(ctx, -3, DUK_DEFPROP_SET_WRITABLE | DUK_DEFPROP_HAVE_VALUE);	
	
	// set up  the _canboat variable - initially undefined
	duk_push_string(ctx, "_canboat");
	duk_push_undefined(ctx);
	duk_def_prop(ctx, -3, DUK_DEFPROP_SET_WRITABLE | DUK_DEFPROP_HAVE_VALUE);
	
#if 0	
    duk_push_string(ctx, "test");
    duk_push_c_function(ctx, test , DUK_VARARGS /* arguments*/);
    duk_def_prop(ctx, -3, DUK_DEFPROP_HAVE_VALUE | DUK_DEFPROP_SET_WRITABLE | DUK_DEFPROP_SET_CONFIGURABLE);
#endif

#if DUK_DUMP
    duk_push_string(ctx, "JS_throw_test");
    duk_push_c_function(ctx, jstest, 2 /* arguments*/);
    duk_def_prop(ctx, -3, DUK_DEFPROP_HAVE_VALUE | DUK_DEFPROP_SET_WRITABLE | DUK_DEFPROP_SET_CONFIGURABLE);
    
    duk_push_string(ctx, "duktapeDump");
    duk_push_c_function(ctx, dukDump, 0 /* arguments*/);
    duk_def_prop(ctx, -3, DUK_DEFPROP_HAVE_VALUE | DUK_DEFPROP_SET_WRITABLE | DUK_DEFPROP_SET_CONFIGURABLE);
    
    duk_push_string(ctx, "consoleDump");
    duk_push_c_function(ctx, consoleDump , 0 /* arguments*/);
    duk_def_prop(ctx, -3, DUK_DEFPROP_HAVE_VALUE | DUK_DEFPROP_SET_WRITABLE | DUK_DEFPROP_SET_CONFIGURABLE);
    
    duk_push_string(ctx, "JS_mainThread");
    duk_push_c_function(ctx, duk_mainThread, 0 /* arguments*/);
    duk_def_prop(ctx, -3, DUK_DEFPROP_HAVE_VALUE | DUK_DEFPROP_SET_WRITABLE | DUK_DEFPROP_SET_CONFIGURABLE);
#endif

    duk_pop(ctx);
	}