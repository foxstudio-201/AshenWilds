#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shobjidl.h>
#include "windows/GameWindowIcon.h"

void IdentifyGameProcess(){
    SetCurrentProcessExplicitAppUserModelID(L"FoxStudio.AshenWilds");
}
void ApplyGameWindowIcon(void* window){
    const auto hwnd=static_cast<HWND>(window);
    if(!hwnd)return;
    struct Icons {
        HICON load(int x,int y) const {
            return static_cast<HICON>(LoadImageW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(101),IMAGE_ICON,
                                                 GetSystemMetrics(x),GetSystemMetrics(y),0));
        }
        HICON smallIcon=load(SM_CXSMICON,SM_CYSMICON),largeIcon=load(SM_CXICON,SM_CYICON);
        ~Icons(){if(smallIcon)DestroyIcon(smallIcon);if(largeIcon)DestroyIcon(largeIcon);}
    };
    static const Icons icons;
    if(icons.largeIcon){
        SetClassLongPtrW(hwnd,GCLP_HICON,reinterpret_cast<LONG_PTR>(icons.largeIcon));
        SendMessageW(hwnd,WM_SETICON,ICON_BIG,reinterpret_cast<LPARAM>(icons.largeIcon));
    }
    if(icons.smallIcon){
        SetClassLongPtrW(hwnd,GCLP_HICONSM,reinterpret_cast<LONG_PTR>(icons.smallIcon));
        SendMessageW(hwnd,WM_SETICON,ICON_SMALL,reinterpret_cast<LPARAM>(icons.smallIcon));
    }
}
