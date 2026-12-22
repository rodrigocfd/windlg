#pragma once
#include "ui_comm.h"

namespace wd::ui {

	/// Base to all native child controls.
	class BaseNativeCtrl : public BaseWindow {
	public:
		virtual ~BaseNativeCtrl() = default;
		constexpr BaseNativeCtrl(const BaseDialog *pParent, WORD ctrlId)
			: BaseWindow{}, _parent{*pParent}, _ctrlId{ctrlId} { }

		const BaseNativeCtrl& enable(bool doEnable) const;
		const BaseNativeCtrl& focus() const;
		[[nodiscard]] HWND hwnd() const override                 { return GetDlgItem(_parent.hwnd(), _ctrlId); }
		[[nodiscard]] constexpr const BaseDialog& parent() const { return _parent; }
		[[nodiscard]] constexpr WORD ctrl_id() const             { return _ctrlId; }
	private:
		const BaseDialog &_parent;
		WORD _ctrlId;
	};

	/// Button control.
	class Button : public BaseNativeCtrl {
	public:
		virtual ~Button() = default;
		constexpr Button(const BaseDialog *pParent, WORD ctrlId) : BaseNativeCtrl{pParent, ctrlId} { }

		[[nodiscard]] std::wstring text() const { return _wd_internal::get_wnd_text(hwnd()); }
		Button& set_text(StrView text);
	};

	/// Check box control.
	class CheckBox : public BaseNativeCtrl {
	public:
		virtual ~CheckBox() = default;
		constexpr CheckBox(const BaseDialog *pParent, WORD ctrlId) : BaseNativeCtrl{pParent, ctrlId} { }

		[[nodiscard]] bool is_checked() const;
		CheckBox& set_check(bool doCheck);
		CheckBox& set_check_and_trigger(bool doCheck);
		[[nodiscard]] std::wstring text() const { return _wd_internal::get_wnd_text(hwnd()); }
		CheckBox& set_text(StrView text);
		CheckBox& set_text_and_resize(StrView text);
	};

	/// Combo box control.
	class ComboBox : public BaseNativeCtrl {
	public:
		virtual ~ComboBox() = default;
		constexpr ComboBox(const BaseDialog *pParent, WORD ctrlId) : BaseNativeCtrl{pParent, ctrlId} { }

		ComboBox& add(StrView item)             { return add({item}); }
		ComboBox& add(std::initializer_list<StrView> items);
		ComboBox& add(std::span<const StrView> items);
		ComboBox& clear();
		[[nodiscard]] size_t count() const;
		[[nodiscard]] std::wstring get(size_t index) const;
		ComboBox& remove(size_t index);
		ComboBox& select(size_t index);
		[[nodiscard]] size_t selected_index() const; // Returns std::dynamic_extent if none.
		[[nodiscard]] std::wstring text() const { return _wd_internal::get_wnd_text(hwnd()); }
	};

	/// Date and time picker control.
	class DateTimePicker final : public BaseNativeCtrl {
	public:
		virtual ~DateTimePicker() = default;
		constexpr DateTimePicker(const BaseDialog *pParent, WORD ctrlId) : BaseNativeCtrl{pParent, ctrlId} { }

		[[nodiscard]] SYSTEMTIME time() const;
		DateTimePicker& set_time(const SYSTEMTIME &st);
		DateTimePicker& set_time(const FILETIME &ft);
	};

	/// Edit control.
	class Edit final : public Button {
	public:
		virtual ~Edit() = default;
		constexpr Edit(const BaseDialog *pParent, WORD ctrlId) : Button{pParent, ctrlId} { }
	};

	/// List view control.
	class ListView final : public BaseNativeCtrl {
	public:
		enum class Align : WORD { left=HDF_LEFT, right=HDF_RIGHT, center=HDF_CENTER };
		enum class Arrow : WORD { none=0, asc=HDF_SORTUP, desc=HDF_SORTDOWN };

		/// A single column of the ListView.
		class Col final {
		public:
			constexpr Col(const ListView &lv, int index)
				: _pLv{&lv}, _index{index} { }

			[[nodiscard]] constexpr int index() const             { return _index; }
			[[nodiscard]] constexpr bool is_valid() const         { return _index >= 0; }
			[[nodiscard]] constexpr const ListView& owner() const { return *_pLv; }
			[[nodiscard]] std::vector<std::wstring> sel_texts() const;
			Col& set_align(Align align);
			Col& set_arrow(Arrow arrow);
			Col& set_width(UINT width);
			Col& set_width_to_fill();
			[[nodiscard]] std::vector<std::wstring> texts() const;
			[[nodiscard]] UINT width() const;
		private:
			const ListView *_pLv; // a reference would disallow copy-assignment
			int _index;
		};

		/// A single item of the ListView.
		class Item final {
		public:
			constexpr Item(const ListView &lv, int index)
				: _pLv{&lv}, _index{index} { }

			const Item& focus() const;
			[[nodiscard]] int icon() const;
			[[nodiscard]] constexpr int index() const             { return _index; }
			[[nodiscard]] bool is_focused() const;
			[[nodiscard]] bool is_selected() const;
			[[nodiscard]] constexpr bool is_valid() const         { return _index >= 0; }
			[[nodiscard]] bool is_visible() const;
			[[nodiscard]] constexpr const ListView& owner() const { return *_pLv; }
			Item& remove();
			const Item& select(bool doSelect) const;
			Item& set_icon(int iconIndex);
			Item& set_text(int col, StrView text);
			[[nodiscard]] std::wstring text(int col) const;

			template<typename T>
			[[nodiscard]] T data() const {
				if constexpr (std::is_pointer_v<T>) {
					return reinterpret_cast<T>(_raw_data());
				} else {
					return static_cast<T>(_raw_data());
				}
			}
			template<typename T>
			const Item& set_data(T value) const {
				if constexpr (std::is_pointer_v<T>) {
					return _raw_set_data(reinterpret_cast<LPARAM>(value));
				} else {
					return _raw_set_data(static_cast<LPARAM>(value));
				}
			}
		private:
			[[nodiscard]] LPARAM _raw_data() const;
			const Item& _raw_set_data(LPARAM data) const;

			const ListView *_pLv; // a reference would disallow copy-assignment
			int _index;
		};

		/// Iterates over items of the ListView.
		class ItemIter final {
		public:
			constexpr ItemIter(const ListView &lv, WORD lvniFlags)
				: _lv{lv}, _flags{lvniFlags}, _cur{lv, -1}, _pCur{nullptr} { }

			[[nodiscard]] const Item* next();
			[[nodiscard]] constexpr const Item* current() const      { return _pCur; }
			void reset();
			[[nodiscard]] std::vector<Item> to_vec();
			[[nodiscard]] constexpr Iterator<ItemIter, Item> begin() { return Iterator<ItemIter, Item>{this}; }
			[[nodiscard]] constexpr Iterator<ItemIter, Item> end()   { return Iterator<ItemIter, Item>{}; }
		private:
			const ListView &_lv;
			WORD _flags;
			Item _cur;
			const Item *_pCur;
		};

		virtual ~ListView() = default;
		constexpr ListView(const BaseDialog *pParent, WORD ctrlId)
			: BaseNativeCtrl{pParent, ctrlId} { }

		ListView& activate_mods()                       { return _raw_activate_mods(nullptr); }       // Subclasses the ListView to implement multiple behaviors.
		ListView& activate_mods(const Menu &popup)      { return _raw_activate_mods(popup.hmenu()); } // Subclasses the ListView to implement multiple behaviors.
		ListView& set_full_row_sel()                    { return _set_lvs_ex(LVS_EX_FULLROWSELECT); }
		ListView& set_grid_lines()                      { return _set_lvs_ex(LVS_EX_GRIDLINES); }
		ListView& set_image_list16(const ImageList &il) { return _raw_set_image_list(il, LVSIL_SMALL); }  // Calls ListView_SetImageList().
		ListView& set_image_list32(const ImageList &il) { return _raw_set_image_list(il, LVSIL_NORMAL); } // Calls ListView_SetImageList().

		[[nodiscard]] constexpr Col col(int index) const { return Col{*this, index}; }
		ListView& col_add(StrView text, UINT width);
		ListView& col_add(StrView text, UINT width, Align align);
		[[nodiscard]] size_t col_count() const;
		[[nodiscard]] Col col_last() const               { return col(static_cast<int>(col_count()) - 1); }

		[[nodiscard]] constexpr Item item(int index) const               { return Item{*this, index}; }
		Item item_add(StrView text, int iconIndex = -1);
		[[nodiscard]] size_t item_count() const;
		[[nodiscard]] Item item_find(StrView text, int col = -1) const   { return _raw_item_find(text, col, false); }
		[[nodiscard]] Item item_find_i(StrView text, int col = -1) const { return _raw_item_find(text, col, true); }
		[[nodiscard]] Item item_focused() const;
		[[nodiscard]] constexpr ItemIter item_iter() const               { return ItemIter{*this, LVNI_ALL}; }
		[[nodiscard]] constexpr ItemIter item_iter_rev() const           { return ItemIter{*this, LVNI_ALL | LVNI_PREVIOUS}; }
		[[nodiscard]] Item item_last() const                             { return item(static_cast<int>(item_count()) - 1); }
		ListView& item_remove_all();
		ListView& item_remove_sel();
		const ListView& item_sel_all(bool doSelect) const;
		[[nodiscard]] constexpr ItemIter item_sel_iter() const           { return ItemIter{*this, LVNI_SELECTED}; }
		[[nodiscard]] constexpr ItemIter item_sel_iter_rev() const       { return ItemIter{*this, LVNI_SELECTED | LVNI_PREVIOUS}; }
		[[nodiscard]] size_t item_sel_count() const;
		ListView& item_sort(std::function<int(Item, Item)> cmpFun);

		/// Possible options to sort a ListView column.
		enum class Sort { asc, desc, asc_i, desc_i };

		/// Specifies the ListView column sorting.
		struct SortCriterion final {
			int index;
			Sort sort;
		};

		/// Example:
		/// item_sort({ {2, ListView::Sort::desc} });
		ListView& item_sort(std::initializer_list<SortCriterion> criteria);

	private:
		ListView& _raw_activate_mods(HMENU hMenu);
		ListView& _raw_set_image_list(const ImageList &il, DWORD lvsil);
		[[nodiscard]] Item _raw_item_find(StrView text, int col, bool caseInsensitive) const;
		ListView& _set_lvs_ex(DWORD exStyle);
	};

	/// Progress bar control.
	class ProgressBar final : public BaseNativeCtrl {
	public:
		enum class State : WORD { normal=PBST_NORMAL, error=PBST_ERROR, pause=PBST_PAUSED };

		virtual ~ProgressBar() = default;
		constexpr ProgressBar(const BaseDialog *pParent, WORD ctrlId) : BaseNativeCtrl{pParent, ctrlId} { }

		[[nodiscard]] int pos() const;
		[[nodiscard]] PBRANGE range() const;
		ProgressBar& set_marquee(bool isMarquee);
		ProgressBar& set_pos(int newPos);
		ProgressBar& set_pos(size_t newPos)               { return set_pos(static_cast<int>(newPos)); }
		ProgressBar& set_range(int minVal, int maxVal);
		ProgressBar& set_range(int minVal, size_t maxVal) { return set_range(minVal, static_cast<int>(maxVal)); }
		ProgressBar& set_state(State state);
	private:
		bool _isMarquee = false;
	};

	/// Radio button control.
	class RadioButton final : public CheckBox {
	public:
		virtual ~RadioButton() = default;
		constexpr RadioButton(const BaseDialog *pParent, WORD ctrlId) : CheckBox{pParent, ctrlId} { }
	};

	/// Static control.
	class Static final : public BaseNativeCtrl {
	public:
		virtual ~Static() = default;
		constexpr Static(const BaseDialog *pParent, WORD ctrlId) : BaseNativeCtrl{pParent, ctrlId} { }

		[[nodiscard]] std::wstring text() const { return _wd_internal::get_wnd_text(hwnd()); }
		Static& set_text(StrView text);
		Static& set_text_and_resize(StrView text);
	};

	/// Status bar control.
	class StatusBar final : public BaseNativeCtrl {
	public:
		/// A single part of the StatusBar.
		class Part final {
		public:
			constexpr Part(const StatusBar &sb, int index)
				: _pSb{&sb}, _index{index} { }

			[[nodiscard]] constexpr int index() const              { return _index; }
			Part& set_text(StrView text);
			[[nodiscard]] constexpr const StatusBar& owner() const { return *_pSb; }
			[[nodiscard]] std::wstring text() const;
		private:
			const StatusBar *_pSb; // a reference would disallow copy-assignment
			int _index;
		};

		virtual ~StatusBar() = default;
		explicit StatusBar(const BaseDialog *pParent, WORD ctrlId = 0);

		StatusBar(const StatusBar&) = delete;
		StatusBar& operator=(const StatusBar&) = delete; // non-copyable
		StatusBar(StatusBar&&) = delete;
		StatusBar& operator=(StatusBar&&) = delete; // non-movable

		[[nodiscard]] constexpr Part part(int index) const { return Part{*this, index}; }
		StatusBar& part_add_fixed(int sizePixels)          { return _raw_add_part(sizePixels, 0); }
		StatusBar& part_add_resizable(int resizeWeight)    { return _raw_add_part(0, resizeWeight); }
		[[nodiscard]] constexpr size_t part_count() const  { return _partsData.size(); }
		[[nodiscard]] constexpr Part part_last() const     { return part(static_cast<int>(part_count()) - 1); }
		StatusBar& resize_to_parent(WPARAM wp, LPARAM lp);
	private:
		StatusBar& _raw_add_part(int sizePixels, int resizeWeight);
		[[nodiscard]] constexpr bool _part_is_fixed(size_t index) const { return _partsData[index].sizePixels > 0; }

		struct PartData final {
			int sizePixels, resizeWeight;
		};
		std::vector<PartData> _partsData{};
		std::vector<int> _rightEdges{}; // to speed up resize operations
	};

}
