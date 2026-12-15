// Inputクラス定義 [input.h]
#pragma once
#include "../main.h"

// マクロ定義
#define VK_0			'0'
#define VK_1			'1'
#define VK_2			'2'
#define VK_3			'3'
#define VK_4			'4'
#define VK_5			'5'
#define VK_6			'6'
#define VK_7			'7'
#define VK_8			'8'
#define VK_9			'9'
#define VK_A			'A'
#define VK_B			'B'
#define VK_C			'C'
#define VK_D			'D'
#define VK_E			'E'
#define VK_F			'F'
#define VK_G			'G'
#define VK_H			'H'
#define VK_I			'I'
#define VK_J			'J'
#define VK_K			'K'
#define VK_L			'L'
#define VK_M			'M'
#define VK_N			'N'
#define VK_O			'O'
#define VK_P			'P'
#define VK_Q			'Q'
#define VK_R			'R'
#define VK_S			'S'
#define VK_T			'T'
#define VK_U			'U'
#define VK_V			'V'
#define VK_W			'W'
#define VK_X			'X'
#define VK_Y			'Y'
#define VK_Z			'Z'

#define JOYBUTTON1		0
#define JOYBUTTON2		1
#define JOYBUTTON3		2
#define JOYBUTTON4		3
#define JOYBUTTON5		4
#define JOYBUTTON6		5
#define JOYBUTTON7		6
#define JOYBUTTON8		7
#define JOYBUTTON9		8
#define JOYBUTTON10		9
#define JOYBUTTON11		10
#define JOYBUTTON12		11
#define JOYBUTTON13		12
#define JOYBUTTON14		13
#define JOYBUTTON15		14
#define JOYBUTTON16		15
#define JOYBUTTON17		16
#define JOYBUTTON18		17
#define JOYBUTTON19		18
#define JOYBUTTON20		19
#define JOYBUTTON21		20
#define JOYBUTTON22		21
#define JOYBUTTON23		22
#define JOYBUTTON24		23
#define JOYBUTTON25		24
#define JOYBUTTON26		25
#define JOYBUTTON27		26
#define JOYBUTTON28		27
#define JOYBUTTON29		28
#define JOYBUTTON30		29
#define JOYBUTTON31		30
#define JOYBUTTON32		31

#define JOYSTICKID3		2
#define JOYSTICKID4		3
#define JOYSTICKID5		4
#define JOYSTICKID6		5
#define JOYSTICKID7		6
#define JOYSTICKID8		7
#define JOYSTICKID9		8
#define JOYSTICKID10	9
#define JOYSTICKID11	10
#define JOYSTICKID12	11
#define JOYSTICKID13	12
#define JOYSTICKID14	13
#define JOYSTICKID15	14
#define JOYSTICKID16	15

#define JOY_DPAD_CENTER	0
#define JOY_DPAD_UP		1
#define JOY_DPAD_RIGHT	2
#define JOY_DPAD_DOWN	4
#define JOY_DPAD_LEFT	8

#define MOUSEBUTTON_L	0
#define MOUSEBUTTON_R	1
#define MOUSEBUTTON_M	2
#define MOUSEBUTTON_X1	3
#define MOUSEBUTTON_X2	4

#define	NUM_KEY_MAX		256			// キー最大数
#define NUM_JOY_MAX		16			// ゲームパッド最大数
#define NUM_BTN_MAX		24			// ゲームパッドボタン最大数
#define NUM_AXIS_MAX	6			// ゲームパッド軸最大数

#define DEADZONE		8192		// デッドゾーン設定

// Inputクラス定義
class Input
{
private:
	static WORD			s_keyState[NUM_KEY_MAX];
	static WORD			s_keyStateTrigger[NUM_KEY_MAX];
	static WORD			s_keyStateRelease[NUM_KEY_MAX];
	static WORD			s_keyStateRepeat[NUM_KEY_MAX];
	static int			s_keyStateRepeatCnt[NUM_KEY_MAX];

	static DWORD		s_joyDev;
	static DWORD		s_joyStart;
	static DWORD		s_joyEnd;
	static DWORD		s_joyCount;
	static DWORD		s_joyMask;
	static JOYINFOEX	s_joyState[NUM_JOY_MAX];
	static JOYCAPSW		s_joyCaps[NUM_JOY_MAX];
	static DWORD		s_joyButtonTrigger[NUM_JOY_MAX];
	static DWORD		s_joyButtonRelease[NUM_JOY_MAX];
	static UINT			s_idxBtn[NUM_BTN_MAX];
	static UINT			s_idxAxs[NUM_AXIS_MAX];

	static POINT		s_ptMouse;
	static POINT		s_ptMouseDelta;
	static POINT		s_ptMousePrev;
	static bool			s_isLocked;
	static bool			s_isMouseCaptured;
	static bool			s_wantsMouseCapture;
	static bool			s_hasCursorClip;
	static bool			s_hasInputFocus;
	static bool			s_resetMouseDelta;
	static RECT			s_cursorClipRect;
	static int			s_mouseWheelDelta;
	static int			s_mouseWheelAccum;

	static void SyncMouseCapture(HWND window);
	static void ReleaseMouseCapture();

public:
	static void Init();
	static void Uninit();
	static void Update();

	static bool GetKeyPress(BYTE vKey);
	static bool GetKeyTrigger(BYTE vKey);
	static bool GetKeyRepeat(BYTE vKey);
	static bool GetKeyRelease(BYTE vKey);

	static DWORD GetJoyCount();
	static JOYINFOEX* GetJoyState(DWORD dwJoyID = JOYSTICKID1);
	static LONG GetJoyX(DWORD dwJoyID = JOYSTICKID1);
	static LONG GetJoyY(DWORD dwJoyID = JOYSTICKID1);
	static LONG GetJoyZ(DWORD dwJoyID = JOYSTICKID1);
	static LONG GetJoyR(DWORD dwJoyID = JOYSTICKID1);
	static LONG GetJoyU(DWORD dwJoyID = JOYSTICKID1);
	static LONG GetJoyV(DWORD dwJoyID = JOYSTICKID1);
	static float GetJoyfX(DWORD dwJoyID = JOYSTICKID1);
	static float GetJoyfY(DWORD dwJoyID = JOYSTICKID1);
	static float GetJoyfZ(DWORD dwJoyID = JOYSTICKID1);
	static float GetJoyfR(DWORD dwJoyID = JOYSTICKID1);
	static float GetJoyfU(DWORD dwJoyID = JOYSTICKID1);
	static float GetJoyfV(DWORD dwJoyID = JOYSTICKID1);
	static bool GetJoyButton(DWORD dwBtnNo = JOYBUTTON1, DWORD dwJoyID = JOYSTICKID1);
	static bool GetJoyTrigger(DWORD dwBtnNo = JOYBUTTON1, DWORD dwJoyID = JOYSTICKID1);
	static bool GetJoyRelease(DWORD dwBtnNo = JOYBUTTON1, DWORD dwJoyID = JOYSTICKID1);
	static DWORD GetJoyDpad(DWORD dwJoyID = JOYSTICKID1);
	static bool GetJoyDpadUp(DWORD dwJoyID = JOYSTICKID1);
	static bool GetJoyDpadRight(DWORD dwJoyID = JOYSTICKID1);
	static bool GetJoyDpadDown(DWORD dwJoyID = JOYSTICKID1);
	static bool GetJoyDpadLeft(DWORD dwJoyID = JOYSTICKID1);
	static DWORD GetJoyID() { return s_joyDev; }
	static void SetJoyID(DWORD dwJoyID) { s_joyDev = dwJoyID; }

	static void SetLock(bool lock) { s_isLocked = lock; }
	static bool IsLocked() { return s_isLocked; }

	static POINT* GetMousePosition();
	static POINT GetMouseDelta();
	// 固定希望はフォーカス喪失中も保持する。視点操作には実際の固定状態を使う。
	static void SetMouseCapture(bool capture);
	static bool IsMouseCaptureRequested() { return s_wantsMouseCapture; }
	static bool IsMouseCaptured() { return s_isMouseCaptured; }
	static void OnFocusLost();
	static void OnWindowBoundsChanged();
	static int GetMouseWheelDelta();
	static void AddMouseWheelDelta(int delta);
	static bool GetMouseButton(DWORD dwBtnID = MOUSEBUTTON_L);
	static bool GetMouseTrigger(DWORD dwBtnID = MOUSEBUTTON_L);
	static bool GetMouseRelease(DWORD dwBtnID = MOUSEBUTTON_L);
};
