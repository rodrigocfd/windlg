#pragma once
#include "ui_base.h"
#include "sys.h"
#include <CommCtrl.h>

namespace wd::ui {

	[[nodiscard]] int dpi_x(int xVal);
	[[nodiscard]] int dpi_y(int yVal);
	[[nodiscard]] inline POINT dpi_pt(int xVal, int yVal) { return {.x = dpi_x(xVal), .y = dpi_y(yVal)}; }
	[[nodiscard]] inline POINT dpi_pt(POINT ptVal)        { return dpi_pt(ptVal.x, ptVal.y); }
	[[nodiscard]] inline SIZE  dpi_sz(int xVal, int yVal) { return {.cx = dpi_x(xVal), .cy = dpi_y(yVal)}; }
	[[nodiscard]] inline SIZE  dpi_sz(SIZE szVal)         { return dpi_sz(szVal.cx, szVal.cy); }

	void msg_ok(const BaseDialog *pOwner, StrView title, StrView body);
	void msg_warn(const BaseDialog *pOwner, StrView title, StrView body);
	void msg_err(const BaseDialog *pOwner, StrView title, StrView body);
	[[nodiscard]] bool msg_ask(const BaseDialog *pOwner, StrView title, StrView body, StrView okBtn = L"OK");
	void msg_about(const BaseDialog *pOwner, WORD iconId = 0);

	[[nodiscard]] std::wstring file_open(const BaseDialog *pOwner, StrView pipedFilterSpec);
	[[nodiscard]] std::vector<std::wstring> file_open_multi(const BaseDialog *pOwner, StrView pipedFilterSpec);
	[[nodiscard]] std::wstring file_save(const BaseDialog *pOwner, StrView pipedFilterSpec);
	[[nodiscard]] std::wstring folder_open(const BaseDialog *pOwner, StrView defFolder = {});

	/// Layout behavior when parent window resizes.
	enum class Lay : BYTE {
		hold_hold, hold_move, hold_resz,
		move_hold, move_move, move_resz,
		resz_hold, resz_move, resz_resz,
	};

	/// Automates layout behavior when parent window resizes.
	class Layout final {
	public:
		explicit Layout(const BaseDialog *pParent, size_t numCtrlsReserve = 0);
		void rearrange(WORD req, SIZE sz) const;
		Layout& add(Lay layoutBehavior, WORD ctrlId);
		Layout& add(Lay layoutBehavior, std::initializer_list<WORD> ctrlIds);
	private:
		struct Child final {
			HWND hCtrl;
			Lay  lay;
			RECT rcOrig;
		};
		const BaseDialog *_pParent;
		std::vector<Child> _children;
		SIZE _szOrig; // original size of parent client area
	};

	/// Manages an HIMAGELIST.
	class ImageList final {
	public:
		~ImageList() { destroy(); }
		constexpr ImageList()
			: _hIL{nullptr}, _resolution{0} { }

		[[nodiscard]] size_t count() const { return ImageList_GetImageCount(_hIL); }
		ImageList& create16()              { return _raw_create(16); }
		ImageList& create32()              { return _raw_create(32); }
		ImageList& destroy();
		[[nodiscard]] constexpr HIMAGELIST himglist() const { return _hIL; }

		ImageList& add_file_ext(std::initializer_list<StrView> fileExts);
		ImageList& add_resource(std::initializer_list<WORD> iconIds);
		ImageList& add_file_ext(StrView fileExt) { return add_file_ext({fileExt}); }
		ImageList& add_resource(WORD iconId)               { return add_resource({iconId}); }
	private:
		ImageList& _raw_create(int resolution);

		HIMAGELIST _hIL;
		int _resolution;
	};

	/// Automates IDropTarget usage.
	class DropTarget final {
	private:
		struct Impl final : public IDropTarget {
			HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void **ppvObject) override;
			ULONG   STDMETHODCALLTYPE AddRef() override;
			ULONG   STDMETHODCALLTYPE Release() override;
			HRESULT STDMETHODCALLTYPE DragEnter(IDataObject *pDataObj, DWORD grfKeyState, POINTL pt, DWORD *pdwEffect) override;
			HRESULT STDMETHODCALLTYPE DragOver(DWORD grfKeyState, POINTL pt, DWORD *pdwEffect) override;
			HRESULT STDMETHODCALLTYPE DragLeave() override { return S_OK; }
			HRESULT STDMETHODCALLTYPE Drop(IDataObject *pDataObj, DWORD grfKeyState, POINTL pt, DWORD *pdwEffect) override;

			LONG refCount = 1;
			HWND hWndTarget = nullptr;
			bool proceedDrop = false;
			std::vector<std::wstring> filesCache{};
		};

	public:
		DropTarget() : _pImpl{} { }

		DropTarget(const DropTarget&) = delete;
		DropTarget& operator=(const DropTarget&) = delete; // non-copyable
		DropTarget(DropTarget&&) = delete;
		DropTarget& operator=(DropTarget&&) = delete; // non-movable

		std::expected<void, HRESULT> register_drag_drop(const BaseWindow *pWnd) { return _raw_register(pWnd->hwnd()); } // Must be revoked, otherwise will leak memory.
		std::expected<void, HRESULT> register_drag_drop(const BaseWindow &wnd)  { return _raw_register(wnd.hwnd()); }   // Must be revoked, otherwise will leak memory.
		std::expected<void, HRESULT> revoke_drag_drop();
	private:
		std::expected<void, HRESULT> _raw_register(HWND hWnd);

		ComPtr<Impl> _pImpl;
	};

	class MenuSub;

	/// Non-owning wrapper to HMENU.
	class Menu {
	public:
		virtual ~Menu() = default;
		constexpr explicit Menu(HMENU hMenu) : _hMenu{hMenu} { }

		[[nodiscard]] constexpr HMENU hmenu() const { return _hMenu; }

		Menu& add(StrView text, WORD cmdId);
		Menu& add_sep();
		[[nodiscard]] MenuSub add_sub(StrView text);
		Menu& enable_cmd(bool doEnable, WORD cmdId)   { return enable_cmd(doEnable, {cmdId}); }
		Menu& enable_cmd(bool doEnable, std::initializer_list<WORD> cmdIds);

		[[nodiscard]] WORD item_cmd(int index) const  { return static_cast<WORD>(GetMenuItemID(_hMenu, index)); }
		Menu& set_default_cmd(WORD cmdId);
		Menu& set_cmd_text(WORD cmdId, StrView text);
		const Menu& show_at_point(POINT pos, HWND hOwner, HWND hChildCoordsRelativeTo) const;
		[[nodiscard]] Menu sub_menu(UINT index) const { return Menu{GetSubMenu(_hMenu, index)}; }
	protected:
		HMENU _hMenu;
	};

	/// Manages an HMENU resource.
	class MenuResource final : public Menu {
	public:
		~MenuResource() { destroy(); }
		constexpr MenuResource() : Menu{nullptr} { }

		constexpr MenuResource(MenuResource &&other) : Menu{other._hMenu} { other._hMenu = nullptr; }
		MenuResource& operator=(MenuResource &&other);

		MenuResource& destroy();
		MenuResource& create_popup();    // Calls CreatePopupMenu() to create a popup/context menu.
		MenuResource& create_toplevel(); // Calls CreateMenu() to create a top level menu for a window.
		[[nodiscard]] HMENU leak();
		MenuResource& load_from_resource(HINSTANCE hInst, WORD menuId); // Calls LoadMenu().
		MenuResource& load_from_resource(HWND hParent, WORD menuId);    // Calls LoadMenu().
	};

	/// Temporary object for a submenu being added.
	class MenuSub final {
	public:
		constexpr MenuSub(HMENU hMenu0, HMENU hMenu1, HMENU hMenu2) :
			_hMenu0{hMenu0}, _hMenu1{hMenu1}, _hMenu2{hMenu2} { }

		MenuSub& add(StrView text, WORD cmdId);
		MenuSub& add_sep();
		[[nodiscard]] MenuSub add_sub(StrView text);
		[[nodiscard]] constexpr MenuSub up() const { return _hMenu2 ? MenuSub{_hMenu0, _hMenu1, nullptr} : MenuSub{_hMenu0, nullptr, nullptr}; }
	private:
		[[nodiscard]] Menu _current() const;
		HMENU _hMenu0, _hMenu1, _hMenu2; // up to 3 levels
	};

}
