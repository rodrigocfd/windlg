#include "ui_comm.h"
#include "sys.h"
#include <shellapi.h>
#include <ShObjIdl.h>
using std::expected;
using std::initializer_list;
using std::pair;
using std::unexpected;
using std::vector;
using std::wstring;
using namespace wd;
using namespace wd::ui;

[[nodiscard]] static pair<int, int> log_pixels() {
	static int logPixelsX = 0, logPixelsY = 0;
	if (!logPixelsX) {
		const HDC hdcScreen = GetDC(nullptr);
		logPixelsX = GetDeviceCaps(hdcScreen, LOGPIXELSX);
		logPixelsY = GetDeviceCaps(hdcScreen, LOGPIXELSY);
		ReleaseDC(nullptr, hdcScreen);
	}
	return {logPixelsX, logPixelsY};
}

int ui::dpi_x(int xVal) {
	const auto [logPixelsX, logPixelsY] = log_pixels();
	return MulDiv(xVal, logPixelsX, 96);
}

int ui::dpi_y(int yVal) {
	const auto [logPixelsX, logPixelsY] = log_pixels();
	return MulDiv(yVal, logPixelsY, 96);
}


static bool taskdlg_base(const BaseDialog *pOwner, PCWSTR icon, bool isAsk,
	StrView title, StrView top, StrView body, StrView okBtn)
{
	const TASKDIALOG_BUTTON customBtns[] = {
		{.nButtonID = IDOK,     .pszButtonText = okBtn.empty() ? L"&OK" : okBtn.c_str()},
		{.nButtonID = IDCANCEL, .pszButtonText = L"&Cancel"},
	};
	const UINT nBtns = isAsk ? 2 : 1;

	const TASKDIALOGCONFIG tdc{
		.cbSize = sizeof(TASKDIALOGCONFIG),
		.hwndParent = pOwner ? pOwner->hwnd() : nullptr,
		.hInstance = HIWORD(icon) ? nullptr : GetModuleHandleW(nullptr), // TD_*_ICON constants will have HIWORD set
		.dwFlags = TDF_ALLOW_DIALOG_CANCELLATION | TDF_POSITION_RELATIVE_TO_WINDOW,
		.pszWindowTitle = title.c_str(),
		.pszMainIcon = icon,
		.pszMainInstruction = top.c_str(),
		.pszContent = body.c_str(),
		.cButtons = nBtns,
		.pButtons = customBtns,
	};

	int pnButton = 0;
	TaskDialogIndirect(&tdc, &pnButton, nullptr, nullptr);
	return pnButton == IDOK;
}

void ui::msg_ok(const BaseDialog *pOwner, StrView title, StrView body) {
	taskdlg_base(pOwner, TD_INFORMATION_ICON, false, title, {}, body, {});
}

void ui::msg_warn(const BaseDialog *pOwner, StrView title, StrView body) {
	taskdlg_base(pOwner, TD_WARNING_ICON, false, title, {}, body, {});
}

void ui::msg_err(const BaseDialog *pOwner, StrView title, StrView body) {
	taskdlg_base(pOwner, TD_ERROR_ICON, false, title, {}, body, {});
}

bool ui::msg_ask(const BaseDialog *pOwner, StrView title, StrView body, StrView okBtn) {
	return taskdlg_base(pOwner, TD_WARNING_ICON, true, title, {}, body, okBtn);
}

void ui::msg_about(const BaseDialog *pOwner, WORD iconId) {
	auto exVer = VersionInfo::load();
	if (!exVer) [[unlikely]] {
		MessageBoxW(nullptr,
			str::fmt(L"VersionInfo failed:\n%s", str::fmt_err(exVer.error(), true)).c_str(),
			L"Error", MB_ICONERROR);
		return;
	}
	const VersionInfo ver = std::move(*exVer);

	const wstring title = str::fmt(L"%s v%u.%u.%u",
		ver.fileDescription, ver.version[0], ver.version[1], ver.version[2]);

	const wstring cdate = str::to_wide(__DATE__), ctime = str::to_wide(__TIME__);
	const wstring msg = str::fmt(
		L"%s\n"
		L"Written in C++23 with WinDlg\n"
		L"%s"
		L"Built %s %s",
		ver.legalCopyright,
	#ifdef _MSC_VER
		str::fmt(L"Compiled with MSVC v%u.%u\n", _MSC_VER / 100, _MSC_VER % 100),
	#else
		L"",
	#endif
		cdate, ctime);

	taskdlg_base(pOwner, iconId ? MAKEINTRESOURCEW(iconId) : TD_INFORMATION_ICON,
		false, L"About", title, msg, {});
}


[[nodiscard]] static pair<vector<wstring>, vector<COMDLG_FILTERSPEC>> build_filter_spec(
	StrView pipedFilterSpec)
{
	// Example:
	// L"MP3 audio files|*.mp3|"
	// L"All files      |*.*"

	vector<wstring> filtersBuf = str::Split{wstring{pipedFilterSpec.sv()}, L"|"}.to_vec();
	vector<COMDLG_FILTERSPEC> filters{};
	filters.reserve(filtersBuf.size() / 2);
	for (size_t i = 0; i < filtersBuf.size(); i += 2) {
		str::trim_spaces(filtersBuf[i]);
		str::trim_spaces(filtersBuf[i + 1]);
		filters.emplace_back(filtersBuf[i].c_str(), filtersBuf[i + 1].c_str());
	}
	return {filtersBuf, filters};
}

wstring ui::file_open(const BaseDialog *pOwner, StrView pipedFilterSpec) {
	ComPtr<IFileOpenDialog> fod{};
	(void)fod.co_create_instance(CLSID_FileOpenDialog);

	FILEOPENDIALOGOPTIONS defOpts = 0;
	fod->GetOptions(&defOpts);
	fod->SetOptions(defOpts | FOS_FORCEFILESYSTEM | FOS_FILEMUSTEXIST);

	const auto [filtersBuf, filters] = build_filter_spec(pipedFilterSpec);
	fod->SetFileTypes(static_cast<UINT>(filters.size()), filters.data());
	fod->SetFileTypeIndex(1); // one-based

	if (fod->Show(pOwner->hwnd()) == HRESULT_FROM_WIN32(ERROR_CANCELLED))
		return {}; // user cancelled

	ComPtr<IShellItem> item{};
	fod->GetResult(item.pptr());

	CoString filenameBuf{};
	item->GetDisplayName(SIGDN_FILESYSPATH, filenameBuf.pptr());
	return wstring{filenameBuf.begin(), filenameBuf.end()};
}

vector<wstring> ui::file_open_multi(const BaseDialog *pOwner, StrView pipedFilterSpec) {
	ComPtr<IFileOpenDialog> fod{};
	(void)fod.co_create_instance(CLSID_FileOpenDialog);

	FILEOPENDIALOGOPTIONS defOpts = 0;
	fod->GetOptions(&defOpts);
	fod->SetOptions(defOpts | FOS_FORCEFILESYSTEM | FOS_FILEMUSTEXIST | FOS_ALLOWMULTISELECT);

	const auto [filtersBuf, filters] = build_filter_spec(pipedFilterSpec);
	fod->SetFileTypes(static_cast<UINT>(filters.size()), filters.data());
	fod->SetFileTypeIndex(1); // one-based

	if (fod->Show(pOwner->hwnd()) == HRESULT_FROM_WIN32(ERROR_CANCELLED))
		return {}; // user cancelled

	ComPtr<IShellItemArray> arr{};
	fod->GetResults(arr.pptr());

	DWORD count = 0;
	arr->GetCount(&count);

	vector<wstring> filenames{}; // to be returned
	filenames.reserve(count);

	for (DWORD i = 0; i < count; ++i) {
		ComPtr<IShellItem> item{};
		arr->GetItemAt(i, item.pptr());

		CoString filenameBuf{};
		item->GetDisplayName(SIGDN_FILESYSPATH, filenameBuf.pptr());
		filenames.emplace_back(filenameBuf.begin(), filenameBuf.end());
	}
	return filenames;
}

wstring ui::file_save(const BaseDialog *pOwner, StrView pipedFilterSpec) {
	ComPtr<IFileSaveDialog> fsd{};
	(void)fsd.co_create_instance(CLSID_FileSaveDialog);

	FILEOPENDIALOGOPTIONS defOpts = 0;
	fsd->GetOptions(&defOpts);
	fsd->SetOptions(defOpts | FOS_FORCEFILESYSTEM | FOS_STRICTFILETYPES);

	const auto [filtersBuf, filters] = build_filter_spec(pipedFilterSpec);
	fsd->SetFileTypes(static_cast<UINT>(filters.size()), filters.data());
	fsd->SetFileTypeIndex(1); // one-based

	if (!filtersBuf.empty()) [[likely]] {
		wstring defExt = filtersBuf[1].substr(2); // 1st extension; remove "*.", leave just the letters
		fsd->SetDefaultExtension(defExt.c_str()); // so that chosen extension is automatically appended to file name
	}

	if (fsd->Show(pOwner->hwnd()) == HRESULT_FROM_WIN32(ERROR_CANCELLED))
		return {}; // user cancelled

	ComPtr<IShellItem> item{};
	fsd->GetResult(item.pptr());

	CoString filenameBuf{};
	item->GetDisplayName(SIGDN_FILESYSPATH, filenameBuf.pptr());
	return wstring{filenameBuf.begin(), filenameBuf.end()};
}

wstring ui::folder_open(const BaseDialog *pOwner, StrView defFolder) {
	ComPtr<IFileOpenDialog> fod{};
	(void)fod.co_create_instance(CLSID_FileOpenDialog);

	FILEOPENDIALOGOPTIONS defOpts = 0;
	fod->GetOptions(&defOpts);
	fod->SetOptions(defOpts | FOS_FORCEFILESYSTEM | FOS_FILEMUSTEXIST | FOS_PICKFOLDERS);

	ComPtr<IShellItem> ishDefFolder{};
	if (!defFolder.empty() && path::is_dir(defFolder)) {
		SHCreateItemFromParsingName(defFolder.c_str(), nullptr, IID_IShellItem, ishDefFolder.pptr<void>());
		fod->SetFolder(ishDefFolder.ptr());
	}

	if (fod->Show(pOwner->hwnd()) == HRESULT_FROM_WIN32(ERROR_CANCELLED))
		return {}; // user cancelled

	ComPtr<IShellItem> item{};
	fod->GetResult(item.pptr());

	CoString filenameBuf{};
	item->GetDisplayName(SIGDN_FILESYSPATH, filenameBuf.pptr());
	return wstring{filenameBuf.begin(), filenameBuf.end()};
}


Layout::Layout(const BaseDialog *pParent, size_t numCtrlsReserve)
	: _pParent{pParent}, _children{}, _szOrig{}
{
	if (numCtrlsReserve)
		_children.reserve(numCtrlsReserve);
}

void Layout::rearrange(WORD req, SIZE sz) const {
	if (_children.empty() || req == SIZE_MINIMIZED)
		return; // no need to resize if window is minimized

	const HDWP hdwp = BeginDeferWindowPos(static_cast<int>(_children.size()));

	for (auto &&c : _children) {
		WORD flags = SWP_NOZORDER;

		switch (c.lay) {
		case Lay::move_move: // repos both horz and vert
			flags |= SWP_NOSIZE;
			break;
		case Lay::resz_resz: // resize both horz and vert
			flags |= SWP_NOMOVE;
		}

		DeferWindowPos(hdwp, c.hCtrl, nullptr,
			(c.lay == Lay::move_hold || c.lay == Lay::move_move || c.lay == Lay::move_resz) // horz move
				? sz.cx - _szOrig.cx + c.rcOrig.left
				: c.rcOrig.left, // keep original horz pos
			(c.lay == Lay::hold_move || c.lay == Lay::move_move || c.lay == Lay::resz_move) // vert move
				? sz.cy - _szOrig.cy + c.rcOrig.top
				: c.rcOrig.top, // keep original vert pos
			(c.lay == Lay::resz_hold || c.lay == Lay::resz_move || c.lay == Lay::resz_resz) // horz resize
				? sz.cx - _szOrig.cx + c.rcOrig.right - c.rcOrig.left
				: c.rcOrig.right - c.rcOrig.left, // keep original width
			(c.lay == Lay::hold_resz || c.lay == Lay::move_resz || c.lay == Lay::resz_resz) // vert resize
				? sz.cy - _szOrig.cy + c.rcOrig.bottom - c.rcOrig.top
				: c.rcOrig.bottom - c.rcOrig.top, // keep original height
			flags);
	}

	EndDeferWindowPos(hdwp);
}

Layout& Layout::add(Lay layoutBehavior, WORD ctrlId) {
	if (_children.empty()) { // first control being added?
		RECT rcParent{};
		GetClientRect(_pParent->hwnd(), &rcParent);
		_szOrig.cx = rcParent.right; // save original parent client area
		_szOrig.cy = rcParent.bottom;
	}

	const HWND hCtrl = GetDlgItem(_pParent->hwnd(), ctrlId);
	RECT rcOrig{};
	GetWindowRect(hCtrl, &rcOrig); // relative to screen
	ScreenToClient(_pParent->hwnd(), reinterpret_cast<POINT*>(&rcOrig)); // now relative to parent
	ScreenToClient(_pParent->hwnd(), reinterpret_cast<POINT*>(&rcOrig.right));
	_children.emplace_back(hCtrl, layoutBehavior, rcOrig);
	return *this;
}

Layout& Layout::add(Lay layoutBehavior, initializer_list<WORD> ctrlIds) {
	_children.reserve(_children.size() + ctrlIds.size());
	for (auto &&ctrlId : ctrlIds)
		add(layoutBehavior, ctrlId);
	return *this;
}


ImageList& ImageList::destroy() {
	if (_hIL) {
		ImageList_Destroy(_hIL);
		_hIL = nullptr;
	}
	return *this;
}

ImageList& ImageList::add_file_ext(initializer_list<StrView> fileExts) {
	SHFILEINFOW shfi{};
	wstring extBuf{};
	extBuf.reserve(6); // arbitrary

	for (auto &&fileExt : fileExts) {
		shfi = {0};
		extBuf = L"*.";
		extBuf.append(fileExt.sv());
		SHGetFileInfoW(extBuf.c_str(), FILE_ATTRIBUTE_NORMAL, &shfi, sizeof(shfi),
			SHGFI_USEFILEATTRIBUTES | SHGFI_ICON | (_resolution == 16 ? SHGFI_SMALLICON : SHGFI_LARGEICON));
		ImageList_AddIcon(_hIL, shfi.hIcon);
		DestroyIcon(shfi.hIcon);
	}
	return *this;
}

ImageList& ImageList::add_resource(initializer_list<WORD> iconIds) {
	for (auto &&iconId : iconIds) {
		const HICON hIcon = LoadIconW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(iconId));
		ImageList_AddIcon(_hIL, hIcon);
	}
	return *this;
}

ImageList& ImageList::_raw_create(int resolution) {
	destroy();
	_hIL = ImageList_Create(resolution, resolution, ILC_COLOR32, 1, 4); // arbitrary grow size
	_resolution = resolution;
	return *this;
}


HRESULT STDMETHODCALLTYPE DropTarget::Impl::QueryInterface(REFIID riid, void **ppvObject) {
	if (riid == IID_IDropTarget || riid == IID_IUnknown) {
		AddRef();
		*ppvObject = this;
		return S_OK;
	}
	*ppvObject = nullptr;
	return E_NOINTERFACE;
}

ULONG STDMETHODCALLTYPE DropTarget::Impl::AddRef() {
	return InterlockedIncrement(&refCount);
}

ULONG STDMETHODCALLTYPE DropTarget::Impl::Release() {
	const ULONG c = InterlockedDecrement(&refCount);
	if (!refCount)
		delete this; // allocated in _raw_register()
	return c;
}

[[nodiscard]] static expected<vector<wstring>, HRESULT> get_drop_files(IDataObject *pDataObj) {
	FORMATETC fetc{
		.cfFormat = CF_HDROP,
		.ptd = nullptr,
		.dwAspect = DVASPECT_CONTENT,
		.lindex = -1,
		.tymed = TYMED_HGLOBAL,
	};
	STGMEDIUM medium{};

	if (HRESULT hr = pDataObj->GetData(&fetc, &medium); FAILED(hr)) [[unlikely]] {
		return unexpected{hr};
	}

	const HGLOBAL hFiles = medium.hGlobal;
	const HDROP hDrop = reinterpret_cast<HDROP>(GlobalLock(hFiles));

	const UINT count = DragQueryFileW(hDrop, 0xffff'ffff, nullptr, 0);
	vector<wstring> paths{};
	paths.reserve(count);
	WCHAR buf[MAX_PATH] = {0};
	for (UINT i = 0; i < count; ++i) {
		DragQueryFileW(hDrop, i, buf, ARRAYSIZE(buf));
		paths.emplace_back(buf);
	}

	//DragFinish(hDrop); // will crash ReleaseStgMedium()
	GlobalUnlock(hFiles);
	ReleaseStgMedium(&medium);
	return paths;
}

HRESULT STDMETHODCALLTYPE DropTarget::Impl::DragEnter(IDataObject *pDataObj,
	[[maybe_unused]] DWORD grfKeyState, [[maybe_unused]] POINTL pt, DWORD *pdwEffect)
{
	proceedDrop = false; // restore default
	filesCache.clear();

	HWND hParent = GetAncestor(hWndTarget, GA_ROOT);

	auto resFilesList = get_drop_files(pDataObj);
	if (!resFilesList) [[unlikely]] {
		wstring err = str::fmt_err(resFilesList.error(), true);
		wstring msg = str::fmt(L"IDropTarget failed to get files:\n%s", err);
		MessageBoxW(hParent, msg.c_str(), L"IDropTarget failed", MB_ICONERROR);
		return S_OK;
	}
	filesCache = std::move(*resFilesList);

	LRESULT bRet = SendMessageW(hParent,
		_wd_internal::WM_DROPTARGET_ENTER, _wd_internal::WM_DROPTARGET_ENTER,
		reinterpret_cast<LPARAM>(&filesCache)); // caller receives const*
	proceedDrop = bRet;
	*pdwEffect = bRet ? DROPEFFECT_COPY : DROPEFFECT_NONE;
	return S_OK;
}

HRESULT STDMETHODCALLTYPE DropTarget::Impl::DragOver(
	[[maybe_unused]] DWORD grfKeyState, [[maybe_unused]] POINTL pt, DWORD *pdwEffect)
{
	*pdwEffect = proceedDrop ? DROPEFFECT_COPY : DROPEFFECT_NONE; // preserve from DragEnter
	return S_OK;
}

HRESULT STDMETHODCALLTYPE DropTarget::Impl::Drop([[maybe_unused]] IDataObject *pDataObj,
	[[maybe_unused]] DWORD grfKeyState, [[maybe_unused]] POINTL pt, DWORD *pdwEffect)
{
	if (proceedDrop) {
		SendMessageW(GetAncestor(hWndTarget, GA_ROOT),
			_wd_internal::WM_DROPTARGET_DROP, _wd_internal::WM_DROPTARGET_DROP,
			reinterpret_cast<LPARAM>(&filesCache)); // caller receives non-const*
	}

	proceedDrop = false; // restore default
	filesCache.clear();

	*pdwEffect = DROPEFFECT_COPY;
	return S_OK;
}

expected<void, HRESULT> DropTarget::revoke_drag_drop() {
	if (!_pImpl.ptr())
		return {};

	if (HRESULT hr = RevokeDragDrop(_pImpl->hWndTarget); FAILED(hr)) [[unlikely]] {
		return unexpected{hr};
	}
	return {};
}

expected<void, HRESULT> DropTarget::_raw_register(HWND hWnd) {
	if (_pImpl.ptr()) [[unlikely]] {
		return unexpected{HRESULT_FROM_WIN32(ERROR_ALREADY_REGISTERED)};
	}

	_pImpl = ComPtr<Impl>{new Impl{}};
	if (HRESULT hr = RegisterDragDrop(hWnd, _pImpl.ptr()); FAILED(hr)) [[unlikely]] { // calls AddRef()
		return unexpected{hr};
	}
	_pImpl->hWndTarget = hWnd;
	return {};
}


Menu& Menu::add(StrView text, WORD cmdId) {
	AppendMenuW(_hMenu, MF_STRING, cmdId, text.c_str());
	return *this;
}

Menu& Menu::add_sep() {
	AppendMenuW(_hMenu, MF_SEPARATOR, 0, nullptr);
	return *this;
}

MenuSub Menu::add_sub(StrView text) {
	HMENU hMenuNew = CreatePopupMenu();
	AppendMenuW(_hMenu, MF_POPUP, reinterpret_cast<UINT_PTR>(hMenuNew), text.c_str()); // now owned by parent menu
	return MenuSub{_hMenu, hMenuNew, nullptr}; // non-owning
}

Menu& Menu::enable_cmd(bool doEnable, initializer_list<WORD> cmdIds) {
	for (auto &&cmdId : cmdIds)
		EnableMenuItem(_hMenu, cmdId, MF_BYCOMMAND | (doEnable ? MF_ENABLED : MF_GRAYED));
	return *this;
}

Menu& Menu::set_default_cmd(WORD cmdId) {
	SetMenuDefaultItem(_hMenu, cmdId, FALSE);
	return *this;
}

Menu& Menu::set_cmd_text(WORD cmdId, StrView text) {
	const MENUITEMINFOW mii{
		.cbSize = sizeof(MENUITEMINFOW),
		.fMask = MIIM_STRING,
		.dwTypeData = const_cast<LPWSTR>(text.c_str()),
	};
	SetMenuItemInfoW(_hMenu, cmdId, FALSE, &mii);
	return *this;
}

const Menu& Menu::show_at_point(POINT pos, HWND hOwner, HWND hChildCoordsRelativeTo) const {
	ClientToScreen(hChildCoordsRelativeTo, &pos);
	SetForegroundWindow(hOwner);
	TrackPopupMenu(_hMenu, TPM_LEFTBUTTON, pos.x, pos.y, 0, hOwner, nullptr);
	PostMessageW(hOwner, WM_NULL, 0, 0); // necessary according to TrackPopupMenu docs
	return *this;
}


MenuResource& MenuResource::operator=(MenuResource &&other) {
	destroy();
	std::swap(_hMenu, other._hMenu);
	return *this;
}

MenuResource& MenuResource::destroy() {
	if (_hMenu) {
		DestroyMenu(_hMenu);
		_hMenu = nullptr;
	}
	return *this;
}

MenuResource& MenuResource::create_popup() {
	destroy();
	_hMenu = CreatePopupMenu();
	return *this;
}

MenuResource& MenuResource::create_toplevel() {
	destroy();
	_hMenu = CreateMenu();
	return *this;
}

HMENU MenuResource::leak() {
	HMENU h = _hMenu;
	_hMenu = nullptr;
	return h;
}

MenuResource& MenuResource::load_from_resource(HINSTANCE hInst, WORD menuId) {
	destroy();
	_hMenu = LoadMenuW(hInst, MAKEINTRESOURCEW(menuId));
	return *this;
}

MenuResource& MenuResource::load_from_resource(HWND hParent, WORD menuId) {
	return load_from_resource(reinterpret_cast<HINSTANCE>(GetWindowLongPtrW(hParent, GWLP_HINSTANCE)), menuId);
}


MenuSub& MenuSub::add(StrView text, WORD cmdId) {
	_current().add(text, cmdId);
	return *this;
}

MenuSub& MenuSub::add_sep() {
	_current().add_sep();
	return *this;
}

MenuSub MenuSub::add_sub(StrView text) {
#ifdef _DEBUG
	if (_hMenu2) [[unlikely]] {
		MessageBoxW(nullptr,
			L"MenuSub must be at max 3 levels deep. If you need more, create it manually.",
			L"Menu error", MB_ICONERROR);
		return MenuSub{nullptr, nullptr, nullptr};
	}
#endif

	HMENU hMenuNew = CreatePopupMenu();
	AppendMenuW(_current().hmenu(), MF_POPUP, reinterpret_cast<UINT_PTR>(hMenuNew), text.c_str()); // now owned by parent menu

	return _hMenu1 ? MenuSub{_hMenu0, _hMenu1, hMenuNew} : MenuSub{_hMenu0, hMenuNew, nullptr};
}

Menu MenuSub::_current() const {
	if (_hMenu2)      return Menu{_hMenu2};
	else if (_hMenu1) return Menu{_hMenu1};
	else              return Menu{_hMenu0};
}
