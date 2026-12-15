// Inputクラス実装 [input.cpp]
#include "Input.h"
#include <stdlib.h>
#include <tchar.h>
// 定数
namespace {
	const int KEY_REPEAT_COUNT = 40;

	// ハットスイッチ(角度)→十字キー入力変換
	const DWORD g_dwPOVBit[16] = {
		JOY_DPAD_UP,					//   0度
		JOY_DPAD_UP | JOY_DPAD_RIGHT,	//  45度	
		JOY_DPAD_RIGHT,					//  90度
		JOY_DPAD_RIGHT | JOY_DPAD_DOWN,	// 135度
		JOY_DPAD_DOWN,					// 180度
		JOY_DPAD_DOWN | JOY_DPAD_LEFT,	// 225度
		JOY_DPAD_LEFT,					// 270度
		JOY_DPAD_LEFT | JOY_DPAD_UP,	// 315度
		0 
	};

	const int g_nMouseBtn[] = { VK_LBUTTON, VK_RBUTTON, VK_MBUTTON, VK_XBUTTON1, VK_XBUTTON2 };

	// INIファイル
	const TCHAR g_szSection[100] = _T("config");
	const TCHAR g_szKeyDev[100] = _T("padDev");
	const LPCTSTR g_pszKeyButton[] = {
		_T("padCfg0"), _T("padCfg1"), _T("padCfg2"), _T("padCfg3"),
		_T("padCfg4"), _T("padCfg5"), _T("padCfg6"), _T("padCfg7"),
	};
	const LPCTSTR g_pszKeyAxis[] = {
		_T("padCfgX"), _T("padCfgY"), _T("padCfgZ"),
		_T("padCfgR"), _T("padCfgU"), _T("padCfgV"),
	};
	bool HasWindowFocus(HWND window)
	{
		return window != nullptr && !IsIconic(window) &&
			GetForegroundWindow() == window && GetFocus() == window;
	}

	POINT GetRectCenter(const RECT& rect)
	{
		return { rect.left + (rect.right - rect.left) / 2, rect.top + (rect.bottom - rect.top) / 2 };
	}
}

// 静的メンバ
WORD		Input::s_keyState[NUM_KEY_MAX];
WORD		Input::s_keyStateTrigger[NUM_KEY_MAX];
WORD		Input::s_keyStateRelease[NUM_KEY_MAX];
WORD		Input::s_keyStateRepeat[NUM_KEY_MAX];
int			Input::s_keyStateRepeatCnt[NUM_KEY_MAX];

DWORD		Input::s_joyDev;
DWORD		Input::s_joyStart;
DWORD		Input::s_joyEnd;
DWORD		Input::s_joyCount;
DWORD		Input::s_joyMask;
JOYINFOEX	Input::s_joyState[NUM_JOY_MAX];
JOYCAPSW	Input::s_joyCaps[NUM_JOY_MAX];
DWORD		Input::s_joyButtonTrigger[NUM_JOY_MAX];
DWORD		Input::s_joyButtonRelease[NUM_JOY_MAX];
UINT		Input::s_idxBtn[NUM_BTN_MAX];
UINT		Input::s_idxAxs[NUM_AXIS_MAX];

POINT		Input::s_ptMouse;
POINT		Input::s_ptMouseDelta;
POINT		Input::s_ptMousePrev;
bool		Input::s_isLocked = false;
bool		Input::s_isMouseCaptured = false;
bool		Input::s_wantsMouseCapture = false;
bool		Input::s_hasCursorClip = false;
bool		Input::s_hasInputFocus = false;
bool		Input::s_resetMouseDelta = true;
RECT		Input::s_cursorClipRect{};
int			Input::s_mouseWheelDelta = 0;
int			Input::s_mouseWheelAccum = 0;

// 初期化
void Input::Init()
{
	TCHAR szPath[_MAX_PATH];
	TCHAR szDrive[_MAX_DRIVE];
	TCHAR szDir[_MAX_DIR];
	TCHAR szFName[_MAX_FNAME];
	_tsplitpath(__targv[0], szDrive, szDir, szFName, nullptr);
	_tmakepath(szPath, szDrive, szDir, szFName, _T(".ini"));
	UINT i;
	for (i = 0; i < _countof(g_pszKeyButton); ++i) {
		s_idxBtn[i] = GetPrivateProfileInt(g_szSection, g_pszKeyButton[i], i, szPath);
	}
	for (; i < NUM_BTN_MAX; ++i) {
		s_idxBtn[i] = i;
	}
	for (i = 0; i < _countof(g_pszKeyAxis); ++i) {
		s_idxAxs[i] = GetPrivateProfileInt(g_szSection, g_pszKeyAxis[i], i, szPath);
	}
	for (; i < NUM_AXIS_MAX; ++i) {
		s_idxAxs[i] = i;
	}

	GetJoyCount();

	const DWORD configuredDevice = GetPrivateProfileInt(g_szSection, g_szKeyDev, s_joyDev, szPath);
	if (configuredDevice < NUM_JOY_MAX) s_joyDev = configuredDevice;

	for (DWORD i = 0; i < NUM_JOY_MAX; ++i) {
		JOYINFOEX& ji = s_joyState[i];
		ZeroMemory(&ji, sizeof(ji));
		ji.dwXpos = ji.dwYpos = ji.dwZpos = ji.dwRpos = ji.dwUpos = ji.dwVpos = 32768;
		ji.dwPOV = 65535;
		s_joyButtonTrigger[i] = 0;
		s_joyButtonRelease[i] = 0;
	}
}

// 終了処理
void Input::Uninit()
{
	s_wantsMouseCapture = false;
	OnFocusLost();
}

void Input::OnFocusLost()
{
	ReleaseMouseCapture();
	s_hasInputFocus = false;
	s_resetMouseDelta = true;
	ZeroMemory(s_keyState, sizeof(s_keyState));
	ZeroMemory(s_keyStateTrigger, sizeof(s_keyStateTrigger));
	ZeroMemory(s_keyStateRelease, sizeof(s_keyStateRelease));
	ZeroMemory(s_keyStateRepeat, sizeof(s_keyStateRepeat));
	ZeroMemory(s_keyStateRepeatCnt, sizeof(s_keyStateRepeatCnt));
	ZeroMemory(s_joyButtonTrigger, sizeof(s_joyButtonTrigger));
	ZeroMemory(s_joyButtonRelease, sizeof(s_joyButtonRelease));
	for (auto& state : s_joyState)
	{
		ZeroMemory(&state, sizeof(state));
		state.dwXpos = state.dwYpos = state.dwZpos = state.dwRpos = state.dwUpos = state.dwVpos = 32768;
		state.dwPOV = 65535;
	}
	s_ptMouseDelta = { 0, 0 };
	s_mouseWheelDelta = s_mouseWheelAccum = 0;
}

// 更新
void Input::Update()
{
	const HWND inputWindow = GetWindow();
	if (!HasWindowFocus(inputWindow))
	{
		OnFocusLost();
		return;
	}

	// 復帰時に押されたままのTabなどを、新規の押下として扱わない。
	const bool justFocused = !s_hasInputFocus;
	s_hasInputFocus = true;
	SyncMouseCapture(inputWindow);
	// 蓄積されたホイールデルタを現在フレーム用に移動
	s_mouseWheelDelta = s_mouseWheelAccum;
	s_mouseWheelAccum = 0;

	DWORD i;
	for (i = s_joyStart; i <= s_joyEnd; ++i) {
		if (!(s_joyMask & (1 << i))) continue;
		JOYINFOEX& ji = s_joyState[i];
		DWORD dwButtons = ji.dwButtons;
		ZeroMemory(&ji, sizeof(ji));
		ji.dwSize = sizeof(ji);
		ji.dwFlags = JOY_RETURNALL;
		if (joyGetPosEx(i, &ji) == JOYERR_NOERROR) {
			JOYCAPSW& jc = s_joyCaps[i];
			if (!(jc.wCaps & JOYCAPS_HASZ)) ji.dwZpos = 32768;
			if (!(jc.wCaps & JOYCAPS_HASR)) ji.dwRpos = 32768;
			if (!(jc.wCaps & JOYCAPS_HASU)) ji.dwUpos = 32768;
			if (!(jc.wCaps & JOYCAPS_HASV)) ji.dwVpos = 32768;
			if (!(jc.wCaps & JOYCAPS_HASPOV)) ji.dwPOV = 65535;
			
			DWORD dw = 0;
			for (int j = 0; j < NUM_BTN_MAX; ++j) {
				if (s_idxBtn[j] < NUM_BTN_MAX && (s_joyState[i].dwButtons & (1 << j))) {
					dw |= (1 << s_idxBtn[j]);
				}
			}
			s_joyState[i].dwButtons = dw;
			DWORD* pdwAxis[] = {&ji.dwXpos, &ji.dwYpos, &ji.dwZpos, 
								&ji.dwRpos, &ji.dwUpos, &ji.dwVpos};
			DWORD dwAxs[] = { 32768, 32768, 32768, 32768, 32768, 32768 };
			for (int j = 0; j < NUM_AXIS_MAX; ++j) {
				if (s_idxAxs[j] < NUM_AXIS_MAX)
					dwAxs[j] = *pdwAxis[s_idxAxs[j]];
			}
			s_joyState[i].dwXpos = dwAxs[0];
			s_joyState[i].dwYpos = dwAxs[1];
			s_joyState[i].dwZpos = dwAxs[2];
			s_joyState[i].dwRpos = dwAxs[3];
			s_joyState[i].dwUpos = dwAxs[4];
			s_joyState[i].dwVpos = dwAxs[5];

			s_joyState[i].dwPOV &= 0x0FFFF;
			s_joyButtonTrigger[i] = justFocused ? 0 : (dwButtons ^ s_joyState[i].dwButtons) & s_joyState[i].dwButtons;
			s_joyButtonRelease[i] = justFocused ? 0 : (dwButtons ^ s_joyState[i].dwButtons) & ~s_joyState[i].dwButtons;
		} else {
			ZeroMemory(&ji, sizeof(ji));
			ji.dwXpos = ji.dwYpos = ji.dwZpos = ji.dwRpos = ji.dwUpos = ji.dwVpos = 32768;
			ji.dwPOV = 65535;
			s_joyButtonTrigger[i] = 0;
			s_joyButtonRelease[i] = 0;
		}
	}

	for (int nCntKey = 0; nCntKey < NUM_KEY_MAX; nCntKey++) {
		WORD wKeyState;
		switch (nCntKey) {
		case VK_GAMEPAD_A:
			wKeyState = (s_joyState[s_joyDev].dwButtons & JOY_BUTTON1) ? 0x8000 : 0;
			break;
		case VK_GAMEPAD_B:
			wKeyState = (s_joyState[s_joyDev].dwButtons & JOY_BUTTON2) ? 0x8000 : 0;
			break;
		case VK_GAMEPAD_X:
			wKeyState = (s_joyState[s_joyDev].dwButtons & JOY_BUTTON3) ? 0x8000 : 0;
			break;
		case VK_GAMEPAD_Y:
			wKeyState = (s_joyState[s_joyDev].dwButtons & JOY_BUTTON4) ? 0x8000 : 0;
			break;
		case VK_GAMEPAD_RIGHT_SHOULDER:
			wKeyState = (s_joyState[s_joyDev].dwButtons & JOY_BUTTON6) ? 0x8000 : 0;
			break;
		case VK_GAMEPAD_LEFT_SHOULDER:
			wKeyState = (s_joyState[s_joyDev].dwButtons & JOY_BUTTON5) ? 0x8000 : 0;
			break;
		case VK_GAMEPAD_LEFT_TRIGGER:
			wKeyState = ((LONG)s_joyState[s_joyDev].dwZpos - 0x08000 >= DEADZONE) ? 0x8000 : 0;
			break;
		case VK_GAMEPAD_RIGHT_TRIGGER:
			wKeyState = ((LONG)s_joyState[s_joyDev].dwZpos - 0x08000 < -DEADZONE) ? 0x8000 : 0;
			break;
		case VK_GAMEPAD_VIEW:
			wKeyState = (s_joyState[s_joyDev].dwButtons & JOY_BUTTON7) ? 0x8000 : 0;
			break;
		case VK_GAMEPAD_MENU:
			wKeyState = (s_joyState[s_joyDev].dwButtons & JOY_BUTTON8) ? 0x8000 : 0;
			break;
		case VK_GAMEPAD_LEFT_THUMBSTICK_BUTTON:
			wKeyState = (s_joyState[s_joyDev].dwButtons & JOY_BUTTON9) ? 0x8000 : 0;
			break;
		case VK_GAMEPAD_RIGHT_THUMBSTICK_BUTTON:
			wKeyState = (s_joyState[s_joyDev].dwButtons & JOY_BUTTON10) ? 0x8000 : 0;
			break;
		case VK_GAMEPAD_DPAD_UP:
			wKeyState = (g_dwPOVBit[s_joyState[s_joyDev].dwPOV / 4500] & JOY_DPAD_UP) ? 0x8000 : 0;
			break;
		case VK_GAMEPAD_DPAD_DOWN:
			wKeyState = (g_dwPOVBit[s_joyState[s_joyDev].dwPOV / 4500] & JOY_DPAD_DOWN) ? 0x8000 : 0;
			break;
		case VK_GAMEPAD_DPAD_LEFT:
			wKeyState = (g_dwPOVBit[s_joyState[s_joyDev].dwPOV / 4500] & JOY_DPAD_LEFT) ? 0x8000 : 0;
			break;
		case VK_GAMEPAD_DPAD_RIGHT:
			wKeyState = (g_dwPOVBit[s_joyState[s_joyDev].dwPOV / 4500] & JOY_DPAD_RIGHT) ? 0x8000 : 0;
			break;
		case VK_GAMEPAD_LEFT_THUMBSTICK_UP:
			wKeyState = ((LONG)s_joyState[s_joyDev].dwYpos - 32768 < -DEADZONE) ? 0x8000 : 0;
			break;
		case VK_GAMEPAD_LEFT_THUMBSTICK_DOWN:
			wKeyState = ((LONG)s_joyState[s_joyDev].dwYpos - 32768 >= DEADZONE) ? 0x8000 : 0;
			break;
		case VK_GAMEPAD_LEFT_THUMBSTICK_LEFT:
			wKeyState = ((LONG)s_joyState[s_joyDev].dwXpos - 32768 < -DEADZONE) ? 0x8000 : 0;
			break;
		case VK_GAMEPAD_LEFT_THUMBSTICK_RIGHT:
			wKeyState = ((LONG)s_joyState[s_joyDev].dwXpos - 32768 >= DEADZONE) ? 0x8000 : 0;
			break;
		case VK_GAMEPAD_RIGHT_THUMBSTICK_UP:
			wKeyState = ((LONG)s_joyState[s_joyDev].dwRpos - 32768 < -DEADZONE) ? 0x8000 : 0;
			break;
		case VK_GAMEPAD_RIGHT_THUMBSTICK_DOWN:
			wKeyState = ((LONG)s_joyState[s_joyDev].dwRpos - 32768 >= DEADZONE) ? 0x8000 : 0;
			break;
		case VK_GAMEPAD_RIGHT_THUMBSTICK_LEFT:
			wKeyState = ((LONG)s_joyState[s_joyDev].dwUpos - 32768 < -DEADZONE) ? 0x8000 : 0;
			break;
		case VK_GAMEPAD_RIGHT_THUMBSTICK_RIGHT:
			wKeyState = ((LONG)s_joyState[s_joyDev].dwUpos - 32768 >= DEADZONE) ? 0x8000 : 0;
			break;
		default:
			wKeyState = GetAsyncKeyState(nCntKey);
			break;
		}

		s_keyStateTrigger[nCntKey] = justFocused ? 0 : (s_keyState[nCntKey] ^ wKeyState) & wKeyState;
		s_keyStateRelease[nCntKey] = justFocused ? 0 : (s_keyState[nCntKey] ^ wKeyState) & ~wKeyState;

		s_keyStateRepeat[nCntKey] = 0;
		if (wKeyState & 0x8000) {
			s_keyStateRepeatCnt[nCntKey]++;
			if (s_keyStateRepeatCnt[nCntKey] >= KEY_REPEAT_COUNT) {
				s_keyStateRepeatCnt[nCntKey] = 0;
				s_keyStateRepeat[nCntKey] = wKeyState;
			}
		} else {
			s_keyStateRepeatCnt[nCntKey] = KEY_REPEAT_COUNT;
		}

		s_keyState[nCntKey] = wKeyState;
	}

	POINT screenPosition{};
	const bool hasCursorPosition = GetCursorPos(&screenPosition);
	POINT clientPosition = screenPosition;
	if (!hasCursorPosition || !ScreenToClient(inputWindow, &clientPosition))
	{
		ReleaseMouseCapture();
		s_ptMouseDelta = {};
		s_resetMouseDelta = true;
		return;
	}

	s_ptMouse = clientPosition;
	if (s_isMouseCaptured)
	{
		const POINT center = GetRectCenter(s_cursorClipRect);
		if (!SetCursorPos(center.x, center.y))
		{
			ReleaseMouseCapture();
			return;
		}
		s_ptMouseDelta = { screenPosition.x - center.x, screenPosition.y - center.y };
	}
	else
	{
		s_ptMouseDelta = { clientPosition.x - s_ptMousePrev.x, clientPosition.y - s_ptMousePrev.y };
	}

	if (s_resetMouseDelta)
	{
		s_ptMouseDelta = {};
		s_resetMouseDelta = false;
	}
	s_ptMousePrev = clientPosition;
}

// キーボードの押下状態を取得
bool Input::GetKeyPress(BYTE vKey)
{
	if (s_isLocked) return false;
	return (s_keyState[vKey] & 0x8000) ? true : false;
}

// キーボードのトリガ状態を取得
bool Input::GetKeyTrigger(BYTE vKey)
{
	if (s_isLocked) return false;
	return (s_keyStateTrigger[vKey] & 0x8000) ? true : false;
}

// キーボードのリピート状態を取得
bool Input::GetKeyRepeat(BYTE vKey)
{
	return (s_keyStateRepeat[vKey] & 0x8000) ? true : false;
}

// キーボードのリリース状態を取得
bool Input::GetKeyRelease(BYTE vKey)
{
	return (s_keyStateRelease[vKey] & 0x8000) ? true : false;
}

// ゲームパッド接続数取得
DWORD Input::GetJoyCount()
{
	JOYINFO	ji;
	DWORD dwCount = joyGetNumDevs();
	if (dwCount > NUM_JOY_MAX)
		dwCount = NUM_JOY_MAX;
	s_joyDev = s_joyStart = s_joyEnd = s_joyCount = 0;
	s_joyMask = 0;
	for (DWORD i = 0; i < dwCount; ++i) {
		if (joyGetPos(i, &ji) == JOYERR_NOERROR) {
			joyGetDevCapsW(i, &s_joyCaps[i], sizeof(JOYCAPSW));
			s_joyMask |= (1 << i);
			if (!s_joyCount) {
				s_joyDev = s_joyStart = i;
			}
			s_joyEnd = i;
			++s_joyCount;
		}
	}
	return s_joyCount;
}

// ゲームパッド情報取得
JOYINFOEX* Input::GetJoyState(DWORD dwJoyID)
{
	if (dwJoyID >= NUM_JOY_MAX - s_joyStart) return nullptr;
	return &s_joyState[s_joyStart + dwJoyID];
}

LONG Input::GetJoyX(DWORD dwJoyID)
{
	if (dwJoyID >= NUM_JOY_MAX - s_joyStart) return 0L;
	return (LONG)s_joyState[s_joyStart + dwJoyID].dwXpos - 32768;
}

LONG Input::GetJoyY(DWORD dwJoyID)
{
	if (dwJoyID >= NUM_JOY_MAX - s_joyStart) return 0L;
	return (LONG)s_joyState[s_joyStart + dwJoyID].dwYpos - 32768;
}

LONG Input::GetJoyZ(DWORD dwJoyID)
{
	if (dwJoyID >= NUM_JOY_MAX - s_joyStart) return 0L;
	return (LONG)s_joyState[s_joyStart + dwJoyID].dwZpos - 32768;
}

LONG Input::GetJoyR(DWORD dwJoyID)
{
	if (dwJoyID >= NUM_JOY_MAX - s_joyStart) return 0L;
	return (LONG)s_joyState[s_joyStart + dwJoyID].dwRpos - 32768;
}

LONG Input::GetJoyU(DWORD dwJoyID)
{
	if (dwJoyID >= NUM_JOY_MAX - s_joyStart) return 0L;
	return (LONG)s_joyState[s_joyStart + dwJoyID].dwUpos - 32768;
}

LONG Input::GetJoyV(DWORD dwJoyID)
{
	if (dwJoyID >= NUM_JOY_MAX - s_joyStart) return 0L;
	return (LONG)s_joyState[s_joyStart + dwJoyID].dwVpos - 32768;
}

float Input::GetJoyfX(DWORD dwJoyID)
{
	if (dwJoyID >= NUM_JOY_MAX - s_joyStart) return 0.0f;
	DWORD& dwPos = s_joyState[s_joyStart + dwJoyID].dwXpos;
	return ((int)dwPos - 32768) / ((dwPos & 0x8000) ? 32767.0f : 32768.0f);
}

float Input::GetJoyfY(DWORD dwJoyID)
{
	if (dwJoyID >= NUM_JOY_MAX - s_joyStart) return 0.0f;
	DWORD& dwPos = s_joyState[s_joyStart + dwJoyID].dwYpos;
	return -((int)dwPos - 32768) / ((dwPos & 0x8000) ? 32767.0f : 32768.0f);
}

float Input::GetJoyfZ(DWORD dwJoyID)
{
	if (dwJoyID >= NUM_JOY_MAX - s_joyStart) return 0.0f;
	DWORD& dwPos = s_joyState[s_joyStart + dwJoyID].dwZpos;
	return ((int)dwPos - 32768) / ((dwPos & 0x8000) ? 32767.0f : 32768.0f);
}

float Input::GetJoyfR(DWORD dwJoyID)
{
	if (dwJoyID >= NUM_JOY_MAX - s_joyStart) return 0.0f;
	DWORD& dwPos = s_joyState[s_joyStart + dwJoyID].dwRpos;
	return -((int)dwPos - 32768) / ((dwPos & 0x8000) ? 32767.0f : 32768.0f);
}

float Input::GetJoyfU(DWORD dwJoyID)
{
	if (dwJoyID >= NUM_JOY_MAX - s_joyStart) return 0.0f;
	DWORD& dwPos = s_joyState[s_joyStart + dwJoyID].dwUpos;
	return ((int)dwPos - 32768) / ((dwPos & 0x8000) ? 32767.0f : 32768.0f);
}

float Input::GetJoyfV(DWORD dwJoyID)
{
	if (dwJoyID >= NUM_JOY_MAX - s_joyStart) return 0.0f;
	DWORD& dwPos = s_joyState[s_joyStart + dwJoyID].dwVpos;
	return -((int)dwPos - 32768) / ((dwPos & 0x8000) ? 32767.0f : 32768.0f);
}

bool Input::GetJoyButton(DWORD dwBtnNo, DWORD dwJoyID)
{
	if (s_isLocked) return false;
	if (dwJoyID >= NUM_JOY_MAX - s_joyStart || dwBtnNo >= NUM_BTN_MAX) return false;
	return (s_joyState[s_joyStart + dwJoyID].dwButtons & (1 << dwBtnNo)) ? true : false;
}

bool Input::GetJoyTrigger(DWORD dwBtnNo, DWORD dwJoyID)
{
	if (s_isLocked) return false;
	if (dwJoyID >= NUM_JOY_MAX - s_joyStart || dwBtnNo >= NUM_BTN_MAX) return false;
	return (s_joyButtonTrigger[s_joyStart + dwJoyID] & (1 << dwBtnNo)) ? true : false;
}

bool Input::GetJoyRelease(DWORD dwBtnNo, DWORD dwJoyID)
{
	if (dwJoyID >= NUM_JOY_MAX - s_joyStart || dwBtnNo >= NUM_BTN_MAX) return false;
	return (s_joyButtonRelease[s_joyStart + dwJoyID] & (1 << dwBtnNo)) ? true : false;
}

DWORD Input::GetJoyDpad(DWORD dwJoyID)
{
	if (dwJoyID >= NUM_JOY_MAX - s_joyStart) return JOY_DPAD_CENTER;
	return g_dwPOVBit[s_joyState[s_joyStart + dwJoyID].dwPOV / 4500];
}

bool Input::GetJoyDpadUp(DWORD dwJoyID)
{
	if (dwJoyID >= NUM_JOY_MAX - s_joyStart) return false;
	return (g_dwPOVBit[s_joyState[s_joyStart + dwJoyID].dwPOV / 4500] & JOY_DPAD_UP) != 0;
}

bool Input::GetJoyDpadRight(DWORD dwJoyID)
{
	if (dwJoyID >= NUM_JOY_MAX - s_joyStart) return false;
	return (g_dwPOVBit[s_joyState[s_joyStart + dwJoyID].dwPOV / 4500] & JOY_DPAD_RIGHT) != 0;
}

bool Input::GetJoyDpadDown(DWORD dwJoyID)
{
	if (dwJoyID >= NUM_JOY_MAX - s_joyStart) return false;
	return (g_dwPOVBit[s_joyState[s_joyStart + dwJoyID].dwPOV / 4500] & JOY_DPAD_DOWN) != 0;
}

bool Input::GetJoyDpadLeft(DWORD dwJoyID)
{
	if (dwJoyID >= NUM_JOY_MAX - s_joyStart) return false;
	return (g_dwPOVBit[s_joyState[s_joyStart + dwJoyID].dwPOV / 4500] & JOY_DPAD_LEFT) != 0;
}

POINT* Input::GetMousePosition()
{
	return &s_ptMouse;
}

POINT Input::GetMouseDelta()
{
	return s_ptMouseDelta;
}

void Input::SetMouseCapture(bool capture)
{
	if (s_wantsMouseCapture == capture)
	{
		return;
	}

	s_wantsMouseCapture = capture;
	SyncMouseCapture(GetWindow());
}

void Input::OnWindowBoundsChanged()
{
	if (s_isMouseCaptured)
	{
		SyncMouseCapture(GetWindow());
	}
}

void Input::SyncMouseCapture(HWND window)
{
	if (!s_wantsMouseCapture || !HasWindowFocus(window))
	{
		ReleaseMouseCapture();
		return;
	}

	RECT clientRect{};
	if (!GetClientRect(window, &clientRect) || IsRectEmpty(&clientRect))
	{
		ReleaseMouseCapture();
		return;
	}

	POINT topLeft{ clientRect.left, clientRect.top };
	POINT bottomRight{ clientRect.right, clientRect.bottom };
	if (!ClientToScreen(window, &topLeft) || !ClientToScreen(window, &bottomRight))
	{
		ReleaseMouseCapture();
		return;
	}

	const RECT clipRect{ topLeft.x, topLeft.y, bottomRight.x, bottomRight.y };
	if (s_isMouseCaptured && EqualRect(&s_cursorClipRect, &clipRect))
	{
		return;
	}

	if (!ClipCursor(&clipRect))
	{
		ReleaseMouseCapture();
		return;
	}
	s_hasCursorClip = true;
	s_cursorClipRect = clipRect;

	const POINT center = GetRectCenter(clipRect);
	if (!SetCursorPos(center.x, center.y))
	{
		ReleaseMouseCapture();
		return;
	}

	if (!s_isMouseCaptured)
	{
		// 自分が減らした分だけ解除時に戻す。表示されたままなら固定も取り消す。
		if (ShowCursor(FALSE) >= 0)
		{
			ShowCursor(TRUE);
			ReleaseMouseCapture();
			return;
		}
		s_isMouseCaptured = true;
	}

	s_ptMouse = GetRectCenter(clientRect);
	s_ptMousePrev = s_ptMouse;
	s_ptMouseDelta = {};
	s_resetMouseDelta = true;
}

void Input::ReleaseMouseCapture()
{
	// 解除に失敗した場合は、次の入力更新や終了処理で再試行する。
	if (s_hasCursorClip)
	{
		if (ClipCursor(nullptr))
		{
			s_hasCursorClip = false;
		}
		s_ptMouseDelta = {};
		s_resetMouseDelta = true;
	}

	if (s_isMouseCaptured)
	{
		ShowCursor(TRUE);
		s_isMouseCaptured = false;
	}
}

bool Input::GetMouseButton(DWORD dwBtnID)
{
	if (dwBtnID >= _countof(g_nMouseBtn)) return false;
	return GetKeyPress(g_nMouseBtn[dwBtnID]);
}

bool Input::GetMouseTrigger(DWORD dwBtnID)
{
	if (dwBtnID >= _countof(g_nMouseBtn)) return false;
	return GetKeyTrigger(g_nMouseBtn[dwBtnID]);
}

bool Input::GetMouseRelease(DWORD dwBtnID)
{
	if (dwBtnID >= _countof(g_nMouseBtn)) return false;
	return GetKeyRelease(g_nMouseBtn[dwBtnID]);
}

int Input::GetMouseWheelDelta()
{
	return s_mouseWheelDelta;
}

void Input::AddMouseWheelDelta(int delta)
{
	s_mouseWheelAccum += delta;
}
