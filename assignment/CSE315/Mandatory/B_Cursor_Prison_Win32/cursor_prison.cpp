/*
 * ============================================================================
 *  Course      : CSC413 / CSE315 - Design of Operating System
 *  Assignment  : Programming Assignment - Autumn 2026 (Mandatory Section)
 *  Problem     : B. Screen Edge Cursor Prison (Win32 Hook & Window Monitor)
 * ============================================================================
 *
 *  What the program does:
 *  It is a background utility. A Win32 event hook (SetWinEventHook) tells the
 *  program every time the user focuses a different window. While Notepad or
 *  Calculator is the active (foreground) window, the mouse cursor is kept inside
 *  a "safe zone": a box in the middle of the primary monitor that is 50% of the
 *  monitor's width and height. If the cursor tries to cross the edge of the box,
 *  it is pushed 10 pixels back inside, smoothly (in small steps, not one jump).
 *  When the user switches to another window, the cursor is free again.
 *  Ctrl + Shift + Q is a global hotkey: it unlocks the cursor and ends the
 *  program cleanly.
 *
 *  Win32 functions used: GetForegroundWindow, GetWindowText, GetSystemMetrics,
 *  GetCursorPos, SetCursorPos, ClipCursor, RegisterHotKey, SetWinEventHook
 *  (and PeekMessage to receive the messages, Sleep to wait between checks).
 *
 *  How to compile : build_msvc.bat    (Visual Studio "x64 Native Tools Command Prompt")
 *                   build_mingw.bat   (MinGW-w64 / Code::Blocks)
 *                   Both make two programs from this one file:
 *                     cursor_prison.exe            - with a console window that shows messages
 *                     cursor_prison_background.exe - no window at all, runs in the background
 *  How to run     : cursor_prison.exe  (or cursor_prison_background.exe)
 * ============================================================================
 */
#include <windows.h>
#include <stdio.h>
#include <string.h>

#define HOTKEY_ID 1              /* our own number for the Ctrl+Shift+Q hotkey */
#define PUSH_DISTANCE 10         /* how many pixels the cursor is pushed back inside */
#define PUSH_STEPS 5             /* the push is done in 5 small steps, so it looks smooth */
#define PUSH_STEP_DELAY_MS 5     /* short pause between two steps of the push */
#define CHECK_INTERVAL_MS 10     /* how long the loop sleeps between two checks */

/*
 * Set by the hook function below every time the foreground window changes:
 * true while Notepad or Calculator is the active window.
 */
bool targetWindowIsActive = false;


/*
 * isTargetWindow
 * --------------
 * GetWindowText() copies the text of a window's title bar into our buffer.
 * The function returns true if the title contains "Notepad" or "Calculator",
 * our two target applications (for example "Untitled - Notepad").
 * We use GetWindowTextA, the ANSI version, so the title is a normal char string
 * that works with strstr() and printf().
 */
bool isTargetWindow(HWND window)
{
    char windowTitle[256] = "";
    GetWindowTextA(window, windowTitle, sizeof(windowTitle));
    return strstr(windowTitle, "Notepad") != NULL || strstr(windowTitle, "Calculator") != NULL;
}


/*
 * onForegroundWindowChanged   (the Win32 hook function)
 * -------------------------
 * In main() we call SetWinEventHook(EVENT_SYSTEM_FOREGROUND, ...). From then on,
 * Windows calls this function every time ANY window becomes the foreground
 * window, for example when the user clicks on another program or uses Alt+Tab.
 * So we find out about a focus change at once, without asking Windows again
 * and again. The function asks GetForegroundWindow() for the new active window,
 * checks if it is a target, and prints its title (this is the "window monitor").
 * The hook is "out of context": Windows does not inject our code into other
 * programs, it puts a message in our queue, and the call happens inside our own
 * PeekMessage() call (see exitHotkeyPressed), in our own thread.
 * Windows always passes 7 parameters (the hook, the event, the window, ...).
 * We do not need them, so they have no names here, only comments.
 */
void CALLBACK onForegroundWindowChanged(HWINEVENTHOOK /* hook */, DWORD /* event */,
                                        HWND /* window */, LONG /* objectId */,
                                        LONG /* childId */, DWORD /* threadId */,
                                        DWORD /* eventTime */)
{
    HWND activeWindow = GetForegroundWindow();
    targetWindowIsActive = isTargetWindow(activeWindow);

    char windowTitle[256] = "";
    GetWindowTextA(activeWindow, windowTitle, sizeof(windowTitle));
    printf("Foreground window changed: \"%s\"%s\n", windowTitle,
           targetWindowIsActive ? "  <- target" : "");
}


/*
 * calculateSafeZone
 * -----------------
 * GetSystemMetrics(SM_CXSCREEN) and GetSystemMetrics(SM_CYSCREEN) give the width
 * and the height of the PRIMARY monitor in pixels. The safe zone is a rectangle
 * in the middle of it with half the width and half the height. So it starts a
 * quarter of the width from the left and a quarter of the height from the top:
 *     left  = width / 4          top    = height / 4
 *     right = left + width / 2   bottom = top + height / 2
 * Example: on a 1920 x 1080 monitor the safe zone is (480, 270) to (1440, 810).
 */
RECT calculateSafeZone()
{
    int screenWidth = GetSystemMetrics(SM_CXSCREEN);
    int screenHeight = GetSystemMetrics(SM_CYSCREEN);

    RECT safeZone;
    safeZone.left = screenWidth / 4;
    safeZone.top = screenHeight / 4;
    safeZone.right = safeZone.left + screenWidth / 2;
    safeZone.bottom = safeZone.top + screenHeight / 2;
    return safeZone;
}


/*
 * exitHotkeyPressed
 * -----------------
 * In main() we call RegisterHotKey(), which asks Windows to send a WM_HOTKEY
 * message to our program whenever Ctrl+Shift+Q is pressed, even when another
 * program is in front. Here we handle all the messages that are waiting for us
 * with PeekMessage(). This also delivers the hook calls: while PeekMessage()
 * runs, Windows calls onForegroundWindowChanged() for every focus change.
 * Unlike GetMessage(), PeekMessage() does not wait when there is no message,
 * so our loop never gets stuck here.
 * Returns true if one of the messages was our hotkey.
 */
bool exitHotkeyPressed()
{
    bool hotkeyPressed = false;
    MSG message;
    while (PeekMessage(&message, NULL, 0, 0, PM_REMOVE)) {
        if (message.message == WM_HOTKEY && message.wParam == HOTKEY_ID)
            hotkeyPressed = true;
        DispatchMessage(&message);
    }
    return hotkeyPressed;
}


/*
 * lockCursor
 * ----------
 * ClipCursor(&safeZone) tells Windows to keep the cursor inside the rectangle,
 * so the user cannot move it out. We call this in every round of the loop (not
 * only once), because Windows removes the clip by itself in some situations,
 * for example when another window is activated.
 */
void lockCursor(RECT safeZone)
{
    ClipCursor(&safeZone);
}


/*
 * unlockCursor
 * ------------
 * ClipCursor(NULL) removes the limit, so the cursor can move over the whole
 * screen again.
 */
void unlockCursor()
{
    ClipCursor(NULL);
}


/*
 * pushCursorBackInside
 * --------------------
 * Because of ClipCursor(), the cursor cannot leave the safe zone: when the user
 * tries to move it out, it stops on the edge of the zone. This function reads
 * the cursor position with GetCursorPos() and finds out which edge it is
 * touching. Then it moves the cursor 10 pixels back inside with SetCursorPos().
 * To make the movement smooth instead of one jump, the 10 pixels are done in 5
 * small steps of 2 pixels, with a 5 ms pause between the steps.
 * directionX / directionY say which way to push: +1 (right/down), -1 (left/up)
 * or 0 (not at all). At a corner both directions are used.
 * Note: the "right" and "bottom" values of a RECT are just outside the
 * rectangle, so the last position the cursor can reach is right - 1 and bottom - 1.
 */
void pushCursorBackInside(RECT safeZone)
{
    POINT cursorPosition;
    GetCursorPos(&cursorPosition);

    int directionX = 0;
    int directionY = 0;
    if (cursorPosition.x <= safeZone.left)
        directionX = +1;
    if (cursorPosition.x >= safeZone.right - 1)
        directionX = -1;
    if (cursorPosition.y <= safeZone.top)
        directionY = +1;
    if (cursorPosition.y >= safeZone.bottom - 1)
        directionY = -1;

    if (directionX == 0 && directionY == 0)
        return;                                   // not touching an edge, nothing to do

    int stepSize = PUSH_DISTANCE / PUSH_STEPS;   // 2 pixels per step
    for (int step = 1; step <= PUSH_STEPS; step++) {
        SetCursorPos(cursorPosition.x + directionX * stepSize * step,
                     cursorPosition.y + directionY * stepSize * step);
        Sleep(PUSH_STEP_DELAY_MS);
    }
}


/*
 * main
 * ----
 * 1. Calculates the safe zone, registers the Ctrl+Shift+Q hotkey and installs
 *    the foreground-window hook. It also checks the window that is active right
 *    now, because the hook only reports changes.
 * 2. Runs the monitoring loop until the hotkey is pressed:
 *      - if Notepad or Calculator is in front: lock the cursor in the safe zone
 *        and push it back smoothly when it touches an edge;
 *      - otherwise: unlock the cursor (if it was locked).
 *    At the end of every round the loop sleeps for 10 ms with Sleep(). Without
 *    it, the loop would run millions of times per second and keep one CPU core
 *    at 100%. With it, the loop runs about 100 times per second and uses almost
 *    no CPU, because the thread is not running while it sleeps.
 * 3. When the hotkey is pressed: unlocks the cursor, removes the hook and the
 *    hotkey, and ends the program.
 */
int main()
{
    RECT safeZone = calculateSafeZone();

    if (!RegisterHotKey(NULL, HOTKEY_ID, MOD_CONTROL | MOD_SHIFT, 'Q')) {
        printf("Could not register Ctrl+Shift+Q (another program may be using it).\n");
        return 1;
    }

    HWINEVENTHOOK foregroundHook = SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND,
                                                   NULL, onForegroundWindowChanged, 0, 0,
                                                   WINEVENT_OUTOFCONTEXT);
    if (foregroundHook == NULL) {
        printf("Could not install the foreground window hook.\n");
        UnregisterHotKey(NULL, HOTKEY_ID);
        return 1;
    }
    targetWindowIsActive = isTargetWindow(GetForegroundWindow());

    printf("Cursor Prison is running. Safe zone: (%ld, %ld) to (%ld, %ld).\n",
           safeZone.left, safeZone.top, safeZone.right, safeZone.bottom);
    printf("Open Notepad or Calculator to lock the cursor. Press Ctrl+Shift+Q to quit.\n");

    bool cursorIsLocked = false;
    while (!exitHotkeyPressed()) {
        if (targetWindowIsActive) {
            if (!cursorIsLocked) {
                printf("Target window is active: cursor locked.\n");
                cursorIsLocked = true;
            }
            lockCursor(safeZone);
            pushCursorBackInside(safeZone);
        } else if (cursorIsLocked) {
            unlockCursor();
            printf("Target window lost focus: cursor unlocked.\n");
            cursorIsLocked = false;
        }
        Sleep(CHECK_INTERVAL_MS);
    }

    unlockCursor();
    UnhookWinEvent(foregroundHook);
    UnregisterHotKey(NULL, HOTKEY_ID);
    printf("Ctrl+Shift+Q pressed: cursor unlocked, program ended.\n");
    return 0;
}
