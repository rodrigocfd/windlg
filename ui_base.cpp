#include "ui_base.h"
#include <VersionHelpers.h>
#include <CommCtrl.h>
#include <Uxtheme.h>
#include <vsstyle.h>
using std::expected;
using std::initializer_list;
using std::move_only_function;
using std::unexpected;
using std::vector;
using std::wstring_view;
using std::wstring;
using namespace wd;
using namespace wd::ui;

#ifdef _MSC_VER
#pragma comment(lib, "comctl32.lib")
#endif

struct ThreadPack final {
	move_only_function<void()> f;
};

wstring _wd_internal::get_wnd_text(HWND hWnd) {
	const size_t nChars = GetWindowTextLengthW(hWnd);
	wstring buf{};
	buf.resize(nChars + 1);
	GetWindowTextW(hWnd, buf.data(), static_cast<int>(nChars) + 1);
	buf.resize(nChars); // trim terminating null
	return buf;
}


static void show_err_msg(const WCHAR *funcName, DWORD errCode) {
	MessageBoxW(nullptr,
		str::fmt(L"%s failed:\n%s", funcName, str::fmt_err(errCode, true)).c_str(),
		L"UI creation error", MB_ICONERROR);
}

int ui::run_main_dialog(HINSTANCE hInst, int cmdShow, BaseDialog &dlg, initializer_list<Acc> accelTable) {
	struct AccelTable final {
		~AccelTable() { if (hAccel) DestroyAcceleratorTable(hAccel); }
		HACCEL hAccel = nullptr;
	} internalAcc{};

	if (!accelTable.empty()) {
		internalAcc.hAccel = CreateAcceleratorTableW(
			const_cast<ACCEL*>(reinterpret_cast<const ACCEL*>(accelTable.begin())),
			static_cast<int>(accelTable.size()));
		if (!internalAcc.hAccel) [[unlikely]] {
			show_err_msg(L"CreateAcceleratorTable", GetLastError());
			return -1;
		}
	}

	dlg._isModal = false;
	InitCommonControls();
	if (IsWindows8OrGreater()) [[likely]] {
		HANDLE hProcess = GetCurrentProcess();
		BOOL bVal = FALSE;
		BOOL ok = SetUserObjectInformationW(hProcess, UOI_TIMERPROC_EXCEPTION_SUPPRESSION, &bVal, sizeof(BOOL));
		if (!ok) [[unlikely]] {
			DWORD err = GetLastError();
			if (err == ERROR_INVALID_PARAMETER) {
				// Do nothing: Wine doesn't support SetUserObjectInformation for now.
				// https://bugs.winehq.org/show_bug.cgi?id=54951
			}
			show_err_msg(L"SetUserObjectInformation", err);
			return -1;
		}
	}

	CreateDialogParamW(hInst, MAKEINTRESOURCEW(dlg._dlgId), // hWnd member is set in WM_INITDIALOG
		nullptr, BaseDialog::_raw_dlg_proc, reinterpret_cast<LPARAM>(&dlg));
	if (!dlg.hwnd()) [[unlikely]] {
		show_err_msg(L"CreateDialogParam", GetLastError());
		return -1;
	}

	if (dlg._iconId) [[likely]] {
		HANDLE hIcon16 = LoadImageW(hInst, MAKEINTRESOURCEW(dlg._iconId), IMAGE_ICON, 16, 16, LR_DEFAULTCOLOR);
		if (!hIcon16) [[unlikely]] {
			show_err_msg(L"LoadImage 16x16", GetLastError());
			return -1;
		}
		HANDLE hIcon32 = LoadImageW(hInst, MAKEINTRESOURCEW(dlg._iconId), IMAGE_ICON, 32, 32, LR_DEFAULTCOLOR);
		if (!hIcon32) [[unlikely]] {
			show_err_msg(L"LoadImage 32x32", GetLastError());
			return -1;
		}
		SendMessageW(dlg.hwnd(), WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(hIcon16));
		SendMessageW(dlg.hwnd(), WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(hIcon32));
	}

	ShowWindow(dlg.hwnd(), cmdShow);

	bool processDlgMsgs = true; // will inhibit WM_CHAR, set false for text processors and alike
	MSG msg{};
	for (;;) {
		BOOL ret = GetMessageW(&msg, nullptr, 0, 0);
		if (ret == -1) {
			show_err_msg(L"GetMessage", GetLastError());
			return -1;
		} else if (!ret) {
			// WM_QUIT was sent, gracefully terminate the program, wParam is the program exit code.
			// https://learn.microsoft.com/en-us/windows/win32/winmsg/using-messages-and-message-queues
			break;
		}

		// If a child window, will retrieve its top-level parent.
		// If a top-level, use itself.
		HWND hWndContainer = GetAncestor(dlg.hwnd(), GA_ROOT);
		if (!hWndContainer)
			hWndContainer = msg.hwnd;

		// If we have an accelerator table, try to translate the message.
		if (internalAcc.hAccel && TranslateAcceleratorW(hWndContainer, internalAcc.hAccel, &msg))
			continue;

		// Try to process keyboard actions for child controls.
		if (processDlgMsgs && IsDialogMessageW(hWndContainer, &msg))
			continue;

		TranslateMessage(&msg);
		DispatchMessageW(&msg);
	}
	return static_cast<int>(msg.wParam); // can be used as program return value
}

void ui::run_modal_dialog(BaseDialog *pOwner, BaseDialog &dlg) {
	dlg._isModal = true;
	INT_PTR ret = DialogBoxParamW(
		reinterpret_cast<HINSTANCE>(GetWindowLongPtrW(pOwner->hwnd(), GWLP_HINSTANCE)),
		MAKEINTRESOURCEW(dlg._dlgId), pOwner->hwnd(), BaseDialog::_raw_dlg_proc,
		reinterpret_cast<LPARAM>(&dlg));
	if (ret == -1) [[unlikely]] {
		show_err_msg(L"DialogBoxParam", GetLastError());
	}
}

void ui::create_custom_control(BaseDialog *pParent, BaseControl &ctrl, BaseControlOpts &&opts) {
	HINSTANCE hInst = reinterpret_cast<HINSTANCE>(GetWindowLongPtrW(pParent->hwnd(), GWLP_HINSTANCE));
	WNDCLASSEXW wcx{
		.cbSize = sizeof(WNDCLASSEXW),
		.style = opts.classStyle,
		.lpfnWndProc = BaseControl::_raw_wnd_proc,
		.hInstance = hInst,
		.hCursor = opts.hCursor ? opts.hCursor : LoadCursorW(nullptr, IDC_ARROW),
		.hbrBackground = reinterpret_cast<HBRUSH>(static_cast<UINT_PTR>(opts.bgColor) + 1),
	};

	wstring className{};
	if (opts.className) {
		className = opts.className;
	} else {
		className = str::fmt(L"WNDCLASS %x.%x.%x.%x %x.%x.%x %x.%x.%x",
			wcx.style, wcx.lpfnWndProc, wcx.cbClsExtra, wcx.cbWndExtra,
			wcx.hInstance, wcx.hIcon, wcx.hIconSm,
			wcx.hbrBackground, wcx.hIconSm, wcx.lpszMenuName);
	}
	wcx.lpszClassName = className.c_str();

	ATOM atom = RegisterClassExW(&wcx);
	if (!atom) {
		DWORD err = GetLastError();
		if (err == ERROR_CLASS_ALREADY_EXISTS) [[likely]] {
			// https://devblogs.microsoft.com/oldnewthing/20150429-00/?p=44984
			// https://devblogs.microsoft.com/oldnewthing/20041011-00/?p=37603
			// Retrieve atom from existing window class.
			atom = static_cast<ATOM>(GetClassInfoExW(hInst, className.c_str(), &wcx));
			if (!atom) [[unlikely]] {
				show_err_msg(L"GetClassInfoEx", GetLastError());
				return;
			}
		} else [[unlikely]] {
			show_err_msg(L"RegisterClassEx", GetLastError());
			return;
		}
	}

	CreateWindowExW(opts.wndExStyle | (opts.border ? WS_EX_CLIENTEDGE : 0),
		className.c_str(), nullptr, opts.wndStyle,
		opts.position.x, opts.position.y, opts.size.cx, opts.size.cy,
		pParent->hwnd(), reinterpret_cast<HMENU>(opts.ctrlId), hInst, reinterpret_cast<LPVOID>(&ctrl));
	if (!ctrl.hwnd()) [[unlikely]] {
		show_err_msg(L"CreateWindowEx", GetLastError());
	}
}


void BaseDialog::set_wait_cursor(bool isWait) {
	SetCursor(LoadCursorW(nullptr, isWait ? IDC_WAIT : IDC_ARROW));
	_isWaitCursor = isWait;
}

void BaseDialog::enable_ctrls(bool doEnable, initializer_list<WORD> ctrlIds) const {
	for (auto &&ctrlId : ctrlIds)
		EnableWindow(GetDlgItem(hwnd(), ctrlId), doEnable);
}

void BaseDialog::ui_thread(move_only_function<void()> f) const {
	auto pPack = new ThreadPack{std::move(f)};
	SendMessageW(hwnd(), _wd_internal::WM_THREAD, _wd_internal::WM_THREAD, reinterpret_cast<LPARAM>(pPack));
}

[[nodiscard]] static bool handle_wm_thread(UINT msg, WPARAM wp, LPARAM lp) {
	if (msg == _wd_internal::WM_THREAD && wp == _wd_internal::WM_THREAD) {
		auto pPack = reinterpret_cast<ThreadPack*>(lp);
		pPack->f();
		delete pPack;
		return true;
	}
	return false;
}

INT_PTR CALLBACK BaseDialog::_raw_dlg_proc(HWND hWnd, UINT msg, WPARAM wp, LPARAM lp) {
	if (msg == WM_INITDIALOG) {
		BaseDialog *pSelf = reinterpret_cast<BaseDialog*>(lp);
		pSelf->_hWnd = hWnd;
		SetWindowLongPtrW(hWnd, DWLP_USER, reinterpret_cast<LONG_PTR>(pSelf));
	} else if (handle_wm_thread(msg, wp, lp)) {
		return TRUE;
	}

	if (BaseDialog *pSelf = reinterpret_cast<BaseDialog*>(GetWindowLongPtrW(hWnd, DWLP_USER)); pSelf) {
		switch (msg) {
			case WM_CLOSE:         pSelf->on_close(); return TRUE;
			case WM_COMMAND:       return pSelf->on_command(LOWORD(wp), HIWORD(wp));
			case WM_DESTROY:       pSelf->on_destroy(); return TRUE;
			case WM_GETMINMAXINFO: return pSelf->on_get_min_max_info(*reinterpret_cast<MINMAXINFO*>(lp));
			case WM_INITDIALOG:    return pSelf->on_init_dialog();
			case WM_INITMENUPOPUP: pSelf->on_init_menu_popup(reinterpret_cast<HMENU>(wp)); return TRUE;
			case WM_NOTIFY:        return pSelf->on_notify(*reinterpret_cast<NMHDR*>(lp));
			case WM_SIZE:          pSelf->on_size(static_cast<WORD>(wp), {LOWORD(lp), HIWORD(lp)}); return TRUE;

			case WM_SETCURSOR:
				if (pSelf->_isWaitCursor) {
					pSelf->set_wait_cursor(true);
					return TRUE;
				}
				break;
			case _wd_internal::WM_DROPTARGET_ENTER:
				if (wp == _wd_internal::WM_DROPTARGET_ENTER) [[likely]] {
					auto pFiles = reinterpret_cast<const vector<wstring>*>(lp);
					SetWindowLongPtrW(hWnd, DWLP_MSGRESULT, pSelf->on_drag_enter(*pFiles));
					return TRUE;
				}
				break;
			case _wd_internal::WM_DROPTARGET_DROP:
				if (wp == _wd_internal::WM_DROPTARGET_DROP) [[likely]] {
					auto pFiles = reinterpret_cast<vector<wstring>*>(lp); // non-const, can be moved out
					pSelf->on_drag_drop(*pFiles);
					return TRUE;
				}
		}
	}
	return FALSE;
}


static void paint_themed_borders(HWND hWnd, WPARAM wp, LPARAM lp) {
	DefWindowProcW(hWnd, WM_NCPAINT, wp, lp); // make system draw the scrollbar for us

	const DWORD exStyle = static_cast<DWORD>(GetWindowLongPtrW(hWnd, GWL_EXSTYLE));
	if (!(exStyle & WS_EX_CLIENTEDGE) || !IsThemeActive() || !IsAppThemed()) [[unlikely]] {
		return; // no border to be painted
	}

	RECT rc{};
	GetWindowRect(hWnd, &rc); // window outmost coordinates, including margins
	ScreenToClient(hWnd, reinterpret_cast<LPPOINT>(&rc));
	ScreenToClient(hWnd, reinterpret_cast<LPPOINT>(&rc.right));
	OffsetRect(&rc, 2, 2); // because it comes up anchored at -2,-2

	const HDC hdc = GetWindowDC(hWnd);

	// The HRGN which comes in WM_NCPAINT seems to be invalid, so we carve our own.
	RECT rcHole = rc;
	InflateRect(&rcHole, -2, -2);
	const HRGN hrgnHole = CreateRectRgnIndirect(&rcHole);
	const HRGN hrgnClip = CreateRectRgnIndirect(&rc);
	CombineRgn(hrgnClip, hrgnClip, hrgnHole, RGN_DIFF);
	SelectClipRgn(hdc, hrgnClip);

	if (HTHEME hTheme = OpenThemeData(hWnd, L"EDIT"); hTheme) [[likely]] {
		DrawThemeBackground(hTheme, hdc, EP_EDITTEXT, ETS_NORMAL, &rc, nullptr);
		CloseThemeData(hTheme);
	}

	DeleteObject(hrgnClip);
	DeleteObject(hrgnHole);
	ReleaseDC(hWnd, hdc);
}

LRESULT BaseControl::_raw_wnd_proc(HWND hWnd, UINT msg, WPARAM wp, LPARAM lp) {
	if (msg == WM_CREATE) {
		BaseControl *pSelf = reinterpret_cast<BaseControl*>(reinterpret_cast<const CREATESTRUCTW*>(lp)->lpCreateParams);
		pSelf->_hWnd = hWnd;
		SetWindowLongPtrW(hWnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(pSelf));
	} else if (handle_wm_thread(msg, wp, lp)) {
		return 0;
	}

	if (BaseControl *pSelf = reinterpret_cast<BaseControl*>(GetWindowLongPtrW(hWnd, GWLP_USERDATA)); pSelf) {
		switch (msg) {
			case WM_CONTEXTMENU: pSelf->on_context_menu({LOWORD(lp), HIWORD(lp)}); return 0;
			case WM_CREATE:      pSelf->on_create(); return 0;
			case WM_LBUTTONDOWN: pSelf->on_l_button_down(LOWORD(wp), {LOWORD(lp), HIWORD(lp)}); return 0;
			case WM_NCPAINT:     paint_themed_borders(hWnd, wp, lp); return 0;
			case WM_PAINT:       pSelf->on_paint(); return 0;
		}
	}
	return DefWindowProcW(hWnd, msg, wp, lp);
}

void BaseControl::_no_paint() {
	PAINTSTRUCT ps{};
	BeginPaint(hwnd(), &ps);
	EndPaint(hwnd(), &ps);
}
