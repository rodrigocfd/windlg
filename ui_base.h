#pragma once
#include <functional>
#include "str.h"

/// User interface wrappers.
namespace wd::ui {
	class BaseDialog;
	struct BaseControlOpts;
	class BaseControl;
}

namespace _wd_internal {
	inline constexpr UINT WM_THREAD           = WM_APP + 0x3fff;
	inline constexpr UINT WM_DROPTARGET_ENTER = WM_APP + 0x3ffe;
	inline constexpr UINT WM_DROPTARGET_DROP  = WM_APP + 0x3ffd;

	[[nodiscard]] std::wstring get_wnd_text(HWND hWnd);
}

namespace wd::ui {

	/// An accelerator table entry, passed to run_main_dialog(). Has the same layout of ACCEL struct.
	struct Acc final {
		/// A key modifier for an accelerator.
		enum class Key : BYTE {
			none           = FVIRTKEY,
			ctrl           = FVIRTKEY | FCONTROL,
			shift          = FVIRTKEY | FSHIFT,
			alt            = FVIRTKEY | FALT,
			ctrl_shift     = FVIRTKEY | FCONTROL | FSHIFT,
			ctrl_alt       = FVIRTKEY | FCONTROL | FALT,
			shift_alt      = FVIRTKEY | FSHIFT | FALT,
			ctrl_shift_alt = FVIRTKEY | FCONTROL | FSHIFT | FALT,
		};
		Key modifiers;
		WORD vkey;
		WORD cmdId;
	};

	/// Runs the main window, blocking until it's closed.
	int run_main_dialog(HINSTANCE hInst, int cmdShow, BaseDialog &dlg, std::initializer_list<Acc> accelTable = {});

	/// Runs the modal window, blocking until it's closed.
	void run_modal_dialog(BaseDialog *pOwner, BaseDialog &dlg);

	/// Creates the custom control.
	void create_custom_control(BaseDialog *pParent, BaseControl &ctrl, BaseControlOpts &&opts);

	/// Base class to any window.
	class BaseWindow {
	public:
		virtual ~BaseWindow() = default;
		[[nodiscard]] virtual HWND hwnd() const = 0;
	};

	/// Base class to build a dialog.
	class BaseDialog : public BaseWindow {
	public:
		virtual ~BaseDialog() = default;
		constexpr explicit BaseDialog(WORD dlgId, WORD iconId = 0)
			: BaseWindow{}, _dlgId{dlgId}, _iconId{iconId}, _hWnd{nullptr}, _isModal{false}, _isWaitCursor{false} { }

		BaseDialog(const BaseDialog&) = delete;
		BaseDialog& operator=(const BaseDialog&) = delete; // non-copyable
		BaseDialog(BaseDialog&&) = delete;
		BaseDialog& operator=(BaseDialog&&) = delete; // non-movable

		[[nodiscard]] constexpr HWND hwnd() const override { return _hWnd; }
		[[nodiscard]] std::wstring wnd_title() const       { return _wd_internal::get_wnd_text(hwnd()); }
		void set_wnd_title(StrView title)                  { SetWindowTextW(hwnd(), title.c_str()); }
		void set_wait_cursor(bool isWait);

	protected:
		virtual void on_close()                                            { _isModal ? EndDialog(hwnd(), 0) : DestroyWindow(hwnd()); }
		virtual bool on_command(WORD id, WORD code)                        { (void)id; (void)code; return false; }
		virtual void on_destroy()                                          { if (!_isModal) PostQuitMessage(0); }
		virtual bool on_drag_enter(const std::vector<std::wstring> &files) { (void)files; return false; }
		virtual void on_drag_drop(std::vector<std::wstring> &files)        { (void)files; }
		virtual bool on_get_min_max_info(MINMAXINFO &mmi)                  { (void)mmi; return false; }
		virtual bool on_init_dialog()                                      { return true; }
		virtual void on_init_menu_popup(HMENU hMenu)                       { (void)hMenu; }
		virtual bool on_notify(NMHDR &nm)                                  { (void)nm; return false; }
		virtual void on_size(WORD req, SIZE sz)                            { (void)req; (void)sz; }

		/// Calls EnableItem() for multiple controls.
		void enable_ctrls(bool doEnable, std::initializer_list<WORD> ctrlIds) const;

		/// Runs the function in the original UI thread, synchronously. Useful to update the UI from a spawned thread.
		void ui_thread(std::move_only_function<void()> f) const;

	private:
		static INT_PTR CALLBACK _raw_dlg_proc(HWND hWnd, UINT msg, WPARAM wp, LPARAM lp);
		WORD _dlgId, _iconId;
		HWND _hWnd; // set in WM_INITDIALOG
		bool _isModal;
		bool _isWaitCursor;

		friend int run_main_dialog(HINSTANCE, int, BaseDialog&, std::initializer_list<Acc>);
		friend void run_modal_dialog(BaseDialog*, BaseDialog&);
	};

	/// Options to create a custom control.
	struct BaseControlOpts final {
		bool border = true;
		BYTE bgColor = COLOR_WINDOW;
		const WCHAR *className = nullptr;
		DWORD classStyle = CS_DBLCLKS;
		DWORD wndExStyle = WS_EX_LEFT;
		DWORD wndStyle = WS_CHILD | WS_TABSTOP | WS_GROUP | WS_VISIBLE | WS_CLIPCHILDREN | WS_CLIPSIBLINGS;
		HCURSOR hCursor = nullptr;
		POINT position{};
		SIZE size{};
		WORD ctrlId = 0;
	};

	/// Base class to build a custom child control.
	class BaseControl : public BaseWindow {
	public:
		virtual ~BaseControl() = default;
		constexpr BaseControl() : _hWnd{nullptr} { }

		BaseControl(const BaseControl&) = delete;
		BaseControl& operator=(const BaseControl&) = delete; // non-copyable
		BaseControl(BaseControl&&) = delete;
		BaseControl& operator=(BaseControl&&) = delete; // non-movable

		[[nodiscard]] constexpr HWND hwnd() const override { return _hWnd; } // Returns a handle to the control.
	protected:
		virtual void on_create()                         { }
		virtual void on_context_menu(POINT pt)           { (void)pt; }
		virtual void on_l_button_down(WORD vk, POINT pt) { (void)vk; (void)pt; }
		virtual void on_paint()                          { _no_paint(); }
	private:
		static LRESULT CALLBACK _raw_wnd_proc(HWND hWnd, UINT msg, WPARAM wp, LPARAM lp);
		void _no_paint();
		HWND _hWnd; // set in WM_CREATE

		friend void create_custom_control(BaseDialog*, BaseControl&, BaseControlOpts&&);
	};

}
