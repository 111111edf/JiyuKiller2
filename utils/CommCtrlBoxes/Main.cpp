#include "Main.h"
int CustomMessageBox(HINSTANCE hInst, wchar_t* Caption, wchar_t* Content, MSGBOXCALLBACK Callback, DWORD dwStyle, DWORD IconID) {
    MSGBOXPARAMSW plpmbp = { 0 };
    plpmbp.cbSize = sizeof(MSGBOXPARAMSW);
    plpmbp.lpszCaption = Caption;
    plpmbp.lpszText = Content;
    plpmbp.hInstance = hInst;
    plpmbp.dwStyle = dwStyle;
    plpmbp.lpfnMsgBoxCallback = Callback;
    plpmbp.lpszIcon = MAKEINTRESOURCE(IconID);
    return MessageBoxIndirectW(&plpmbp);
}

bool ShowAdvancedTaskDialog(HWND hWndOwner, wchar_t* Caption, wchar_t* MainInstruction, wchar_t* Content, const TASKDIALOG_BUTTON* pButtons, UINT cButtons, PCWSTR Icon) {
    TASKDIALOGCONFIG config = { 0 };
    config.cbSize = sizeof(config);
    config.hwndParent = hWndOwner;
    config.dwFlags = TDF_ENABLE_HYPERLINKS | TDF_ALLOW_DIALOG_CANCELLATION;
    config.pszWindowTitle = Caption;
    config.pszMainInstruction = MainInstruction;
    config.pszContent = Content;
    config.pButtons = pButtons;
    config.cButtons = cButtons;
    config.pszMainIcon = Icon;

    int nButtonPressed = 0;
    HRESULT hr = TaskDialogIndirect(&config, &nButtonPressed, NULL, NULL);

    return SUCCEEDED(hr);
}
