#include "ui_ctrl.h"
using std::function;
using std::initializer_list;
using std::span;
using std::vector;
using std::wstring;
using namespace wd;
using namespace wd::ui;

const BaseNativeCtrl& BaseNativeCtrl::enable(bool doEnable) const {
	EnableWindow(hwnd(), doEnable);
	return *this;
}

const BaseNativeCtrl& BaseNativeCtrl::focus() const {
	PostMessageW(GetParent(hwnd()), WM_NEXTDLGCTL, reinterpret_cast<WPARAM>(hwnd()), MAKELPARAM(TRUE, 0));
	return *this;
}


Button& Button::set_text(StrView text) {
	SetWindowTextW(hwnd(), text.c_str());
	return *this;
}


bool CheckBox::is_checked() const {
	return SendMessageW(hwnd(), BM_GETCHECK, 0, 0) == BST_CHECKED;
}

CheckBox& CheckBox::set_check(bool doCheck) {
	SendMessageW(hwnd(), BM_SETCHECK, doCheck ? BST_CHECKED : BST_UNCHECKED, 0);
	return *this;
}

CheckBox& CheckBox::set_check_and_trigger(bool doCheck) {
	set_check(doCheck);
	SendMessageW(parent().hwnd(), WM_COMMAND, MAKEWPARAM(ctrl_id(), BN_CLICKED), reinterpret_cast<LPARAM>(hwnd()));
	return *this;
}

CheckBox& CheckBox::set_text(StrView text) {
	SetWindowTextW(hwnd(), text.c_str());
	return *this;
}

CheckBox& CheckBox::set_text_and_resize(StrView text) {
	set_text(text);
	SIZE sz{};
	SendMessageW(hwnd(), BCM_GETIDEALSIZE, 0, reinterpret_cast<LPARAM>(&sz));
	SetWindowPos(hwnd(), nullptr, 0, 0, sz.cx, sz.cy, SWP_NOZORDER | SWP_NOMOVE);
	return *this;
}


ComboBox& ComboBox::add(initializer_list<StrView> items) {
	for (auto &&item : items)
		SendMessageW(hwnd(), CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(item.c_str()));
	return *this;
}

ComboBox& ComboBox::add(span<const StrView> items) {
	for (auto &&item : items)
		SendMessageW(hwnd(), CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(item.c_str()));
	return *this;
}

ComboBox& ComboBox::clear() {
	SendMessageW(hwnd(), CB_RESETCONTENT, 0, 0);
	return *this;
}

size_t ComboBox::count() const {
	return SendMessageW(hwnd(), CB_GETCOUNT, 0, 0);
}

wstring ComboBox::get(size_t index) const {
	const size_t nChars = SendMessageW(hwnd(), CB_GETLBTEXTLEN, index, 0);
	wstring buf(nChars + 1, L'\0');
	SendMessageW(hwnd(), CB_GETLBTEXT, index, reinterpret_cast<LPARAM>(buf.data()));
	buf.resize(nChars);
	return buf;
}

ComboBox& ComboBox::remove(size_t index) {
	SendMessageW(hwnd(), CB_DELETESTRING, index, 0);
	return *this;
}

ComboBox& ComboBox::select(size_t index) {
	SendMessageW(hwnd(), CB_SETCURSEL, index, 0);
	return *this;
}

size_t ComboBox::selected_index() const {
	LRESULT idx = SendMessageW(hwnd(), CB_GETCURSEL, 0, 0);
	return idx == CB_ERR ? std::dynamic_extent : static_cast<size_t>(idx);
}


SYSTEMTIME DateTimePicker::time() const {
	SYSTEMTIME st{};
	DateTime_GetSystemtime(hwnd(), &st);
	return st;
}

DateTimePicker& DateTimePicker::set_time(const SYSTEMTIME &st) {
	DateTime_SetSystemtime(hwnd(), GDT_VALID, &st);
	return *this;
}

DateTimePicker& DateTimePicker::set_time(const FILETIME &ft) {
	SYSTEMTIME st{};
	FileTimeToSystemTime(&ft, &st);
	return set_time(st);
}


vector<wstring> ListView::Col::sel_texts() const {
	vector<wstring> texts{};
	texts.reserve(owner().item_sel_count());

	const HWND hLv = owner().hwnd();
	int idx = -1;
	for (;;) {
		idx = ListView_GetNextItem(hLv, idx, LVNI_ALL | LVNI_SELECTED);
		if (idx == -1) break;
		texts.emplace_back(owner().item(idx).text(_index));
	}
	return texts;
}

ListView::Col& ListView::Col::set_align(Align align) {
	const HWND hHeader = ListView_GetHeader(owner().hwnd());
	HDITEMW hdi{.mask = HDI_FORMAT};
	Header_GetItem(hHeader, _index, &hdi); // first, retrieve current

	hdi.fmt &= ~(HDF_CENTER | HDF_LEFT | HDF_RIGHT); // clear all three
	hdi.fmt |= (static_cast<WORD>(align) & (HDF_LEFT | HDF_CENTER | HDF_RIGHT)); // sanitize
	Header_SetItem(hHeader, _index, &hdi);
	return *this;
}

ListView::Col& ListView::Col::set_arrow(Arrow arrow) {
	const HWND hHeader = ListView_GetHeader(owner().hwnd());
	const size_t numCols = Header_GetItemCount(hHeader);

	for (size_t i = 0; i < numCols; ++i) {
		HDITEMW hdi{.mask = HDI_FORMAT};
		Header_GetItem(hHeader, i, &hdi); // first, retrieve current

		hdi.fmt &= ~(HDF_SORTDOWN | HDF_SORTUP); // clear all two
		if (i == static_cast<size_t>(_index)) // only the targeted column will have the flag set
			hdi.fmt |= (static_cast<WORD>(arrow) & (HDF_SORTDOWN | HDF_SORTUP)); // sanitize
		Header_SetItem(hHeader, i, &hdi);
	}
	return *this;
}

ListView::Col& ListView::Col::set_width(UINT width) {
	ListView_SetColumnWidth(owner().hwnd(), _index, width);
	return *this;
}

ListView::Col& ListView::Col::set_width_to_fill() {
	const HWND hLv = owner().hwnd();
	const size_t numCols = Header_GetItemCount(ListView_GetHeader(hLv));
	if (numCols == 0)
		return *this;

	UINT cxUsed = 0;
	for (size_t i = 0; i < numCols; ++i) {
		if (i != static_cast<size_t>(_index))
			cxUsed += ListView_GetColumnWidth(hLv, i); // retrieve cx of each column, but us
	}

	RECT rc{};
	GetClientRect(hLv, &rc); // list view client area
	return set_width(rc.right - cxUsed);
}

vector<wstring> ListView::Col::texts() const {
	size_t num = owner().item_count();
	vector<wstring> texts{};
	texts.reserve(num);

	for (size_t i = 0; i < num; ++i)
		texts.emplace_back(owner().item(static_cast<int>(i)).text(_index));
	return texts;
}

UINT ListView::Col::width() const {
	return ListView_GetColumnWidth(owner().hwnd(), _index);
}


const ListView::Item& ListView::Item::focus() const {
	ListView_SetItemState(owner().hwnd(), _index, LVIS_FOCUSED, LVIS_FOCUSED);
	return *this;
}

int ListView::Item::icon() const {
	LVITEMW lvi{
		.mask = LVIF_IMAGE,
		.iItem = _index,
	};
	ListView_GetItem(owner().hwnd(), &lvi);
	return lvi.iImage;
}

bool ListView::Item::is_focused() const {
	return ListView_GetItemState(owner().hwnd(), _index, LVIS_FOCUSED) == LVIS_FOCUSED;
}

bool ListView::Item::is_selected() const {
	return ListView_GetItemState(owner().hwnd(), _index, LVIS_SELECTED) == LVIS_SELECTED;
}

bool ListView::Item::is_visible() const {
	return ListView_IsItemVisible(owner().hwnd(), _index);
}

ListView::Item& ListView::Item::remove() {
	ListView_DeleteItem(owner().hwnd(), _index);
	return *this;
}

const ListView::Item& ListView::Item::select(bool doSelect) const {
	ListView_SetItemState(owner().hwnd(), _index, doSelect ? LVIS_SELECTED : 0, LVIS_SELECTED);
	return *this;
}

ListView::Item& ListView::Item::set_icon(int iconIndex) {
	LVITEMW lvi{
		.mask = LVIF_IMAGE,
		.iItem = _index,
		.iImage = iconIndex,
	};
	ListView_SetItem(owner().hwnd(), &lvi);
	return *this;
}

ListView::Item& ListView::Item::set_text(int col, StrView text) {
	ListView_SetItemText(owner().hwnd(), _index, col, const_cast<LPWSTR>(text.c_str()));
	return *this;
}

wstring ListView::Item::text(int col) const {
	const HWND hLv = owner().hwnd();
	UINT curBufSz = static_cast<UINT>(wstring{}.capacity());
	wstring buf{};

	for (;;) {
		buf.resize(curBufSz);

		LVITEMW lvi{
			.mask = LVIF_TEXT,
			.iSubItem = static_cast<int>(col),
			.pszText = buf.data(),
			.cchTextMax = static_cast<int>(curBufSz),
		};

		UINT recvChars = static_cast<UINT>(
			SendMessageW(hLv, LVM_GETITEMTEXTW, _index, reinterpret_cast<LPARAM>(&lvi)));
		recvChars += 1; // plus terminating null count

		if (recvChars < curBufSz) { // to break, must have at least 1 char gap
			buf.resize(recvChars - 1);
			return buf;
		}

		curBufSz += 40; // double the buffer size to try again
	}
}

LPARAM ListView::Item::_raw_data() const {
	LVITEMW lvi{
		.mask = LVIF_PARAM,
		.iItem = _index,
	};
	ListView_GetItem(owner().hwnd(), &lvi);
	return lvi.lParam;
}

const ListView::Item& ListView::Item::_raw_set_data(LPARAM value) const {
	LVITEMW lvi{
		.mask = LVIF_PARAM,
		.iItem = _index,
		.lParam = value,
	};
	ListView_SetItem(owner().hwnd(), &lvi);
	return *this;
}


const ListView::Item* ListView::ItemIter::next() {
	int idx = ListView_GetNextItem(_lv.hwnd(), _cur.index(), _flags);
	_cur = Item{_lv, idx};
	if (idx == -1) {
		reset();
	} else {
		_pCur = &_cur;
	}
	return _pCur;
}

void ListView::ItemIter::reset() {
	_cur = Item{_lv, -1};
	_pCur = nullptr;
}

vector<ListView::Item> ListView::ItemIter::to_vec() {
	vector<Item> items{};
	if (_flags == LVNI_ALL || _flags == LVNI_PREVIOUS) { // all items
		size_t num = _lv.item_count();
		items.reserve(num);
		for (size_t i = 0; i < num; ++i) // the indexes are simply sequential
			items.emplace_back(_lv, static_cast<int>(i));
	} else {
		size_t num = (_flags & LVNI_SELECTED) ? _lv.item_sel_count() : 20; // arbitrary
		items.reserve(num);
		while (const Item *pItem = next())
			items.emplace_back(*pItem);
	}
	return items;
}


static int raw_add_col(HWND hLv, StrView text, UINT width) {
	LVCOLUMNW lvc{
		.mask = LVCF_TEXT | LVCF_WIDTH,
		.cx = static_cast<int>(width),
		.pszText = const_cast<LPWSTR>(text.c_str()),
	};
	return ListView_InsertColumn(hLv, 0xffff, &lvc); // insert as the last column
}

ListView& ListView::col_add(StrView text, UINT width) {
	raw_add_col(hwnd(), text, width);
	return *this;
}

ListView& ListView::col_add(StrView text, UINT width, Align align) {
	int idx = raw_add_col(hwnd(), text, width);
	if (align != Align::left)
		Col{*this, idx}.set_align(align);
	return *this;
}

size_t ListView::col_count() const {
	return Header_GetItemCount(ListView_GetHeader(hwnd()));
}

ListView::Item ListView::item_add(StrView text, int iconIndex) {
	LVITEMW lvi{
		.mask = LVIF_TEXT | static_cast<UINT>(iconIndex > -1 ? LVIF_IMAGE : 0),
		.iItem = 0x0fff'ffff, // insert as the last item
		.pszText = const_cast<LPWSTR>(text.c_str()),
		.iImage = iconIndex,
	};
	return Item{*this, ListView_InsertItem(hwnd(), &lvi)};
}

size_t ListView::item_count() const {
	return ListView_GetItemCount(hwnd());
}

ListView::Item ListView::item_focused() const {
	return Item{*this, ListView_GetNextItem(hwnd(), -1, LVNI_ALL | LVNI_FOCUSED)};
}

ListView& ListView::item_remove_all() {
	ListView_DeleteAllItems(hwnd());
	return *this;
}

ListView& ListView::item_remove_sel() {
	const HWND hLv = hwnd();
	for (;;) {
		const int idxFound = ListView_GetNextItem(hLv, -1, LVNI_ALL | LVNI_SELECTED);
		if (idxFound == -1)
			break;
		Item{*this, idxFound}.remove();
	}
	return *this;
}

const ListView& ListView::item_sel_all(bool doSelect) const {
	const HWND hLv = hwnd();
	const bool isSingleSel = GetWindowLongPtrW(hLv, GWL_STYLE) & LVS_SINGLESEL;
	if (!isSingleSel) [[likely]] {
		ListView_SetItemState(hLv, -1, doSelect ? LVIS_SELECTED : 0, LVIS_SELECTED);
	}
	return *this;
}

vector<ListView::Item> ListView::item_sel_iter_rev() const {
	// Returns vector because LVNI_SELECTED | LVNI_PREVIOUS doesn't work.
	vector<Item> items{};
	items.reserve(item_sel_count());

	const HWND hLv = hwnd();
	int idx = -1;
	for (;;) {
		idx = ListView_GetNextItem(hLv, idx, LVNI_SELECTED);
		if (idx == -1) break;
		items.emplace_back(*this, idx);
	}

	std::reverse(items.begin(), items.end());
	return items;
}

size_t ListView::item_sel_count() const {
	return ListView_GetSelectedCount(hwnd());
}

ListView& ListView::item_sort(function<int(Item, Item)> cmpFun) {
	struct Nfo final {
		const ListView &lv;
		function<int(Item, Item)> cmpFun;
	};
	Nfo nfo{.lv = *this, .cmpFun = std::move(cmpFun)};

	ListView_SortItemsEx(hwnd(), [](LPARAM idxA, LPARAM idxB, LPARAM lp) -> int { // receives indexes
		auto pNfo = reinterpret_cast<const Nfo*>(lp);
		return (pNfo->cmpFun)(
			Item{pNfo->lv, static_cast<int>(idxA)},
			Item{pNfo->lv, static_cast<int>(idxB)} );
	}, &nfo);
	return *this;
}

ListView& ListView::item_sort(initializer_list<SortCriterion> criteria) {
	item_sort([this, criteria](Item a, Item b) -> int {
		for (auto &&cond : criteria) {
			int cmp = 0;
			switch (cond.sort) {
				case Sort::asc:    cmp = a.text(cond.index).compare(b.text(cond.index)); break;
				case Sort::desc:   cmp = b.text(cond.index).compare(a.text(cond.index)); break;
				case Sort::asc_i:  cmp = str::cmp_i(a.text(cond.index), b.text(cond.index)); break;
				case Sort::desc_i: cmp = str::cmp_i(b.text(cond.index), a.text(cond.index));
			}
			if (cmp)
				return cmp; // no need to compare next col
		}
		return 0; // all cols equal for the 2 items being compared
	});

	const SortCriterion crit0 = *criteria.begin();
	const Arrow arrow = (crit0.sort == Sort::asc || crit0.sort == Sort::asc_i) // 1st item will dictate it
		? Arrow::asc : Arrow::desc;
	Col{*this, crit0.index}.set_arrow(arrow); // courtesy: set the col arrow
	return *this;
}

static void lv_context_menu(HWND hLv, HMENU hMenu, POINT coords, bool hasCtrl, bool hasShift) {
	const HWND hParent = GetParent(hLv);
	if (coords.x != -1 && coords.y != -1) { // fired by a right-click
		ScreenToClient(hLv, &coords); // now relative to listview
		LVHITTESTINFO hti{.pt = coords};
		const int idxOver = ListView_HitTest(hLv, &hti);
		if (idxOver == -1) { // no item was right-clicked
			ListView_SetItemState(hLv, -1, 0, LVIS_SELECTED); // deselect all
		} else if (!hasCtrl && !hasShift) {
			ListView_SetItemState(hLv, idxOver, LVIS_SELECTED | LVIS_FOCUSED,
				LVIS_SELECTED | LVIS_FOCUSED); // if not yet
		}
		PostMessageW(hParent, WM_NEXTDLGCTL, // because a right-click won't set the focus by itself
			reinterpret_cast<WPARAM>(hLv), MAKELPARAM(TRUE, 0));
	} else { // fired by the context meny key or Shift+F10
		const int idxFocus = ListView_GetNextItem(hLv, -1, LVNI_ALL | LVNI_FOCUSED);
		if (idxFocus != -1 && ListView_IsItemVisible(hLv, idxFocus)) {
			RECT rc{};
			ListView_GetItemRect(hLv, idxFocus, &rc, LVIR_BOUNDS);
			coords = {.x = rc.left + 16, .y = rc.top + (rc.bottom - rc.top) / 2};
		} else { // no item is focused and visible
			coords = {.x = 6, .y = 10}; // arbitrary coordinates
		}
	}

	Menu{hMenu}.show_at_point(coords, hParent, hLv);
}

static LRESULT CALLBACK lv_subclass_proc(HWND hLv, UINT uMsg,
	WPARAM wp, LPARAM lp, UINT_PTR idSubclass, DWORD_PTR refData)
{
	HMENU hMenu = reinterpret_cast<HMENU>(refData);

	if (uMsg == WM_KEYDOWN && wp == 'A') {
		const bool hasCtrl = GetKeyState(VK_CONTROL) & 0x8000;
		if (hasCtrl) {
			ListView_SetItemState(hLv, -1, LVIS_SELECTED, LVIS_SELECTED); // Ctrl+A will select all items
		}
	} else if (uMsg == WM_CONTEXTMENU && hMenu) { // right click, context menu key or Shift+F10
		const bool hasCtrl = GetKeyState(VK_CONTROL) & 0x8000;
		const bool hasShift = GetKeyState(VK_SHIFT) & 0x8000;
		const POINT screenCoords{
			.x = static_cast<short>(LOWORD(lp)),
			.y = static_cast<short>(HIWORD(lp)),
		};
		lv_context_menu(hLv, hMenu, screenCoords, hasCtrl, hasShift);
	} else if (uMsg == WM_GETDLGCODE) {
		if (lp && wp == VK_RETURN) { // Enter key
			const WORD ctrlId = static_cast<WORD>(GetDlgCtrlID(hLv));
			NMLVKEYDOWN lvkd{
				.hdr{
					.hwndFrom = hLv,
					.idFrom = ctrlId,
					.code = LVN_KEYDOWN,
				},
				.wVKey = VK_RETURN,
			};
			SendMessageW(GetAncestor(hLv, GA_ROOT), WM_NOTIFY, ctrlId, reinterpret_cast<LPARAM>(&lvkd)); // forward to parent
			return DefSubclassProc(hLv, WM_GETDLGCODE, wp, lp); // dlgcSystem
		}
	} else if (uMsg == WM_NOTIFY) {
		auto pHdr = reinterpret_cast<NMHDR*>(lp); // note: not const!
		if (pHdr->code >= HDN_GETDISPINFO && pHdr->code <= HDN_BEGINDRAG) { // all HDN messages
			pHdr->idFrom = GetDlgCtrlID(hLv); // dangerous games: replace Header ID with ListView's, easier for DLGPROC
			SendMessageW(GetAncestor(hLv, GA_ROOT), WM_NOTIFY, wp, lp); // simply forward to parent
		}
	} else if (uMsg == WM_NCDESTROY) {
		RemoveWindowSubclass(hLv, lv_subclass_proc, idSubclass);
	}
	return DefSubclassProc(hLv, uMsg, wp, lp);
}

ListView& ListView::_raw_activate_mods(HMENU hMenu) {
	static UINT idSubclass = 1;
	DWORD_PTR param = reinterpret_cast<DWORD_PTR>(hMenu);
	SetWindowSubclass(hwnd(), lv_subclass_proc, idSubclass++, param);
	return *this;
}

ListView& ListView::_raw_set_image_list(const ImageList &il, DWORD lvsil) {
#ifdef _DEBUG
	if (!(GetWindowLongPtrW(hwnd(), GWL_STYLE) & LVS_SHAREIMAGELISTS)) [[unlikely]] {
		MessageBoxW(parent().hwnd(), L"ListView doesn't have LVS_SHAREIMAGELISTS.", L"Bad list view.", MB_ICONERROR);
	}
#endif
	ListView_SetImageList(hwnd(), il.himglist(), lvsil);
	return *this;
}

ListView::Item ListView::_raw_item_find(StrView text, int col, bool caseInsensitive) const {
	const size_t numItems = item_count();
	const size_t numCols = col_count();

	for (size_t i = 0; i < numItems; ++i) {
		const Item itemI{*this, static_cast<int>(i)};
		if (col >= 0) { // check only under a specific column
			if (caseInsensitive) {
				if (str::eq_i(text, itemI.text(col)))
					return itemI;
			} else {
				if (text == itemI.text(col))
					return itemI;
			}
		} else { // check under all cols
			for (size_t c = 0; c < numCols; ++c) {
				if (caseInsensitive) {
					if (str::eq_i(text, itemI.text(static_cast<int>(c))))
						return itemI;
				} else {
					if (text == itemI.text(static_cast<int>(c)))
						return itemI;
				}
			}
		}
	}
	return Item{*this, -1};
}

ListView& ListView::_set_lvs_ex(DWORD exStyle) {
	ListView_SetExtendedListViewStyleEx(hwnd(), exStyle, exStyle);
	return *this;
}


int ProgressBar::pos() const {
	return static_cast<int>(SendMessageW(hwnd(), PBM_GETPOS, 0, 0));
}

PBRANGE ProgressBar::range() const {
	PBRANGE pbr{};
	SendMessageW(hwnd(), PBM_GETRANGE, 0, reinterpret_cast<LPARAM>(&pbr));
	return pbr;
}

ProgressBar& ProgressBar::set_marquee(bool isMarquee) {
	const DWORD curStyle = static_cast<DWORD>(GetWindowLongPtrW(hwnd(), GWL_STYLE));
	if (isMarquee)
		SetWindowLongPtrW(hwnd(), GWL_STYLE, curStyle | PBS_MARQUEE);

	SendMessageW(hwnd(), PBM_SETMARQUEE, isMarquee ? TRUE : FALSE, 0);

	if (!isMarquee)
		SetWindowLongPtrW(hwnd(), GWL_STYLE, curStyle & ~PBS_MARQUEE);

	_isMarquee = isMarquee;
	return *this;
}

ProgressBar& ProgressBar::set_pos(int newPos) {
	if (_isMarquee)
		set_marquee(true); // avoid crash

	SendMessageW(hwnd(), PBM_SETPOS, newPos, 0);
	return *this;
}

ProgressBar& ProgressBar::set_range(int minVal, int maxVal) {
	SendMessageW(hwnd(), PBM_SETRANGE32, minVal, maxVal);
	return *this;
}

ProgressBar& ProgressBar::set_state(State state) {
	SendMessageW(hwnd(), PBM_SETSTATE, static_cast<LPARAM>(state), 0);
	return *this;
}


Static& Static::set_text(StrView text) {
	SetWindowTextW(hwnd(), text.c_str());
	return *this;
}

Static& Static::set_text_and_resize(StrView text) {
	set_text(text); // TODO: remove accel ampersands

	const HWND hwndDesktop = GetDesktopWindow();
	const HDC hdcDesktop = GetDC(hwndDesktop);
	const HDC hdcClone = CreateCompatibleDC(hdcDesktop);

	NONCLIENTMETRICSW ncm{.cbSize = sizeof(NONCLIENTMETRICSW)};
	SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof(ncm), &ncm, 0);
	const HFONT hSysFont = CreateFontIndirectW(&ncm.lfMenuFont);
	const HFONT hPrevFont = reinterpret_cast<HFONT>(SelectObject(hdcClone, hSysFont));

	wstring text2{text.sv()};
	str::trim_spaces(text2);
	const bool isTextEmpty = text2.empty();
	if (isTextEmpty)
		text2 = L"Pj"; // placeholder to get height

	SIZE bounds{};
	GetTextExtentPoint32W(hdcClone, text2.c_str(), static_cast<int>(text2.length()), &bounds);
	if (isTextEmpty)
		bounds.cx = 0; // if no text was given, return just the height

	if (text2.find(L'\n') != wstring::npos) { // multi-line, height must be recalculated
		RECT rc{};
		DrawTextW(hdcClone, text2.c_str(), static_cast<int>(text2.length()), &rc, DT_CALCRECT | DT_EDITCONTROL);
		bounds.cx = rc.right;
		bounds.cy = rc.bottom;
	}

	SetWindowPos(hwnd(), nullptr, 0, 0, bounds.cx, bounds.cy, SWP_NOZORDER | SWP_NOMOVE);

	SelectObject(hdcClone, hPrevFont);
	DeleteObject(hSysFont);
	DeleteDC(hdcClone);
	ReleaseDC(hwndDesktop, hdcDesktop);
	return *this;
}


StatusBar::Part& StatusBar::Part::set_text(StrView text) {
	SendMessageW(owner().hwnd(), SB_SETTEXTW,
		MAKEWPARAM(MAKEWORD(_index, 0), 0),
		reinterpret_cast<LPARAM>(text.c_str()));
	return *this;
}

wstring StatusBar::Part::text() const {
	const HWND hSb = owner().hwnd();
	const WORD len = LOWORD(static_cast<DWORD>(SendMessageW(hSb, SB_GETTEXTLENGTHW, _index, 0)));

	wstring buf(len + 1, L'\0');
	SendMessageW(hSb, SB_GETTEXTW, _index, reinterpret_cast<LPARAM>(buf.data()));
	buf.resize(len);
	return buf;
}


[[nodiscard]] static constexpr WORD next_auto_ctrl_id() {
	static WORD nextId = 0xdfff; // https://stackoverflow.com/a/18192766
	return nextId--;
}

StatusBar::StatusBar(const BaseDialog *pParent, WORD ctrlId)
	: BaseNativeCtrl{pParent, (ctrlId > 0) ? ctrlId : next_auto_ctrl_id()}
{
}

StatusBar& StatusBar::resize_to_parent(WPARAM wp, LPARAM lp) {
	if (wp == SIZE_MINIMIZED || !hwnd())
		return *this;

	SendMessageW(hwnd(), WM_SIZE, 0, 0); // tell status bar to fit parent
	if (_partsData.empty())
		return *this;

	int totalWeight = 0; // total weight of all flex parts
	int cxVariable = LOWORD(lp); // remaning width to be divided among flex parts
	for (size_t i = 0; i < part_count(); ++i) {
		if (_part_is_fixed(i))
			cxVariable -= _partsData[i].sizePixels; // decrease available width room
		else
			totalWeight += _partsData[i].resizeWeight;
	}

	int cxTotal = LOWORD(lp);
	for (size_t i = part_count(); i-- > 0; ) { // fill right edges array with the right edge of each part
		_rightEdges[i] = cxTotal;
		if (_part_is_fixed(i))
			cxTotal -= _partsData[i].sizePixels;
		else
			cxTotal -= (cxVariable / totalWeight) * _partsData[i].resizeWeight;
	}
	SendMessageW(hwnd(), SB_SETPARTS, _rightEdges.size(), reinterpret_cast<LPARAM>(_rightEdges.data()));
	return *this;
}

StatusBar& StatusBar::_raw_add_part(int sizePixels, int resizeWeight) {
	if (!hwnd()) { // not created yet?
		const HINSTANCE hInst = reinterpret_cast<HINSTANCE>(GetWindowLongPtrW(parent().hwnd(), GWLP_HINSTANCE));
		const DWORD parentStyle = static_cast<DWORD>(GetWindowLongPtrW(parent().hwnd(), GWL_STYLE));
		const bool isParentResizable = (parentStyle & WS_MAXIMIZEBOX) || (parentStyle & WS_SIZEBOX);
		const DWORD style = WS_CHILD | WS_VISIBLE | SBARS_TOOLTIPS | (isParentResizable ? SBARS_SIZEGRIP : 0);

		CreateWindowExW(WS_EX_LEFT, STATUSCLASSNAMEW, nullptr, style, 0, 0, 0, 0,
			parent().hwnd(), reinterpret_cast<HMENU>(ctrl_id()), hInst, nullptr);
	}

	_partsData.emplace_back(sizePixels, resizeWeight);
	_rightEdges.emplace_back(0);

	RECT rcParent{};
	GetClientRect(parent().hwnd(), &rcParent);
	resize_to_parent(SIZE_RESTORED, MAKELPARAM(rcParent.right, 0)); // will create all parts
	return *this;
}
