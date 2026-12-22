#pragma once
#include <expected>
#include <span>
#include <string>
#include <vector>

#include <sdkddkver.h>
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <Windows.h>

namespace wd {

	/// A wide string pointer with CoTaskMemAlloc() and CoTaskMemFree().
	class CoString final {
	public:
		~CoString();
		constexpr CoString()                  : _p{nullptr} { }
		constexpr explicit CoString(WCHAR *p) : _p{p} { }

		constexpr CoString(CoString &&other) : _p{other._p} { other._p = nullptr; }
		CoString& operator=(CoString &&other);

		[[nodiscard]] constexpr const WCHAR* c_str() const                  { return _p; }
		[[nodiscard]] size_t length() const                                 { return lstrlenW(_p); }
		[[nodiscard]] constexpr bool empty() const                          { return !length(); }
		[[nodiscard]] constexpr const WCHAR& operator[](size_t index) const { return _p[index]; }
		[[nodiscard]] constexpr WCHAR& operator[](size_t index)             { return _p[index]; }
		[[nodiscard]] constexpr WCHAR** pptr()                              { return &_p; }
		std::expected<void, HRESULT> alloc(const WCHAR *s);

		[[nodiscard]] constexpr const WCHAR* begin() const { return _p; }
		[[nodiscard]] constexpr const WCHAR* end() const   { return _p ? _p + length() : nullptr; }
		[[nodiscard]] constexpr WCHAR* begin()             { return _p; }
		[[nodiscard]] constexpr WCHAR* end()               { return _p ? _p + length() : nullptr; }
	private:
		WCHAR *_p;
	};

	/// A null-terminated std::wstring_view.
	class StrView final {
	public:
		constexpr StrView()                      : _p{nullptr}, _len{0} { }
		constexpr StrView(const std::wstring &s) : _p{s.c_str()}, _len{s.length()} { }
		StrView(const WCHAR *s)                  : _p{s}, _len{static_cast<size_t>(lstrlenW(s))} { }
		StrView(const CoString &s)               : _p{s.c_str()}, _len{s.length()} { }

		[[nodiscard]] constexpr const WCHAR* c_str() const                   { return _p; }
		[[nodiscard]] constexpr size_t length() const                        { return _len; }
		[[nodiscard]] constexpr bool empty() const                           { return !_len; }
		[[nodiscard]] constexpr const WCHAR& operator[](size_t index) const  { return _p[index]; }
		[[nodiscard]] constexpr const WCHAR* begin() const                   { return _p; }
		[[nodiscard]] constexpr const WCHAR* end() const                     { return _p ? _p + _len : nullptr; }
		[[nodiscard]] constexpr std::wstring_view sv() const                 { return std::wstring_view{_p, _len}; } // Converts the StrView to std::wstring_view.
		[[nodiscard]] friend constexpr bool operator==(StrView a, StrView b) { return a.sv() == b.sv(); }
	private:
		const WCHAR *_p;
		size_t _len;
	};

	/// Generic iterator for classes with next() and current() methods.
	template<typename C, typename T>
	class Iterator final {
	public:
		using iterator_category = std::input_iterator_tag;
		using iterator_concept = std::input_iterator_tag;
		using value_type = T;
		using difference_type = std::ptrdiff_t;
		using pointer = const T*;
		using reference = const T&;

		constexpr Iterator()         : _pOwner{nullptr} { }
		explicit Iterator(C *pOwner) : _pOwner{pOwner}  { operator++(); }

		[[nodiscard]] constexpr const T& operator*()  const { return *_pOwner->current(); }
		[[nodiscard]] constexpr const T* operator->() const { return _pOwner->current(); }
		void operator++(int)                                { ++(*this); }

		Iterator& operator++() {
			if (_pOwner) {
				if (!_pOwner->next())
					_pOwner = nullptr;
			}
			return *this;
		}

		[[nodiscard]] friend constexpr bool operator==(const Iterator &a, const Iterator &b) { return a._pOwner == b._pOwner; }
	private:
		C *_pOwner;
	};

}

namespace _wd_internal {

	template<typename T>
	concept IsCharPointer =
		std::is_pointer_v<std::remove_reference_t<T>> &&
		std::same_as<
			std::remove_cv_t<std::remove_pointer_t<std::remove_reference_t<T>>>,
			char>;
	template<typename T>
	concept IsCharArray =
		std::is_array_v<std::remove_reference_t<T>> &&
		std::same_as<
			std::remove_cv_t<std::remove_extent_t<std::remove_reference_t<T>>>,
			char>;
	template<typename T>
	concept IsStdCharClass =
		std::same_as<std::remove_cvref_t<T>, std::string> ||
		std::same_as<std::remove_cvref_t<T>, std::string_view>;
	template<typename T>
	concept IsCharType = IsCharPointer<T> || IsCharArray<T> || IsStdCharClass<T>;

	template<typename T>
	constexpr decltype(auto) fmt_arg(T &&arg) { // used internally by str::fmt
		static_assert(!IsCharType<T>, "ERROR: str::fmt only wide strings are allowed.");
		using U = std::remove_cvref_t<T>;
		static_assert(!std::same_as<U, std::wstring_view>, "ERROR: str::fmt doesn't allow std::wstring_view.");
		if constexpr (std::same_as<U, std::wstring> || std::same_as<U, wd::StrView>) {
			return arg.c_str();
		} else {
			return std::forward<T>(arg);
		}
	}

}

/// String utilities.
namespace wd::str {

	/// String formatting capable of handling std::wstring.
	template<typename ...Args>
	[[nodiscard]] std::wstring fmt(StrView format, Args &&...args) {
		const int nChars = std::swprintf(nullptr, 0, format.c_str(),
			_wd_internal::fmt_arg(std::forward<Args>(args))...); // won't include terminating null
		std::wstring buf(nChars + 1, L'\0'); // alloc receiving buffer
		std::swprintf(buf.data(), buf.size(), format.c_str(), _wd_internal::fmt_arg(std::forward<Args>(args))...);
		buf.resize(nChars);
		return buf;
	}

	std::wstring& capitalize(std::wstring &s);
	[[nodiscard]] int cmp_i(StrView a, StrView b);
	[[nodiscard]] bool ends_with_i(StrView s, std::initializer_list<StrView> suffixes);
	[[nodiscard]] bool starts_with_i(StrView s, std::initializer_list<StrView> prefixes);
	[[nodiscard]] inline bool ends_with_i(StrView s, StrView suffix)   { return ends_with_i(s, {suffix}); }
	[[nodiscard]] inline bool starts_with_i(StrView s, StrView prefix) { return starts_with_i(s, {prefix}); }
	[[nodiscard]] bool ends_with_i(StrView s, WCHAR ch);
	[[nodiscard]] bool starts_with_i(StrView s, WCHAR ch);
	[[nodiscard]] inline bool eq_i(StrView a, StrView b)               { return !cmp_i(a, b); }
	[[nodiscard]] std::wstring fmt_bytes(ULONGLONG numBytes);
	[[nodiscard]] std::wstring fmt_err(HRESULT errCode, bool prefixWithCode = false);
	[[nodiscard]] std::expected<std::wstring, std::wstring> parse(std::span<const BYTE> blob);
	std::wstring& remove_diacritics(std::wstring &s);
	std::wstring& to_lower(std::wstring &s);
	std::wstring& to_upper(std::wstring &s);
	[[nodiscard]] WCHAR to_lower(WCHAR ch);
	[[nodiscard]] WCHAR to_upper(WCHAR ch);
	[[nodiscard]] size_t to_size_t(StrView s, size_t base = 10);
	[[nodiscard]] std::vector<BYTE> to_utf8_blob(const std::wstring &s, bool writeBom = false);
	[[nodiscard]] std::wstring to_wide(std::string_view s);
	std::wstring& trim_left(std::wstring &s, StrView anyChars);
	std::wstring& trim_right(std::wstring &s, StrView anyChars);
	std::wstring& trim_spaces(std::wstring &s);

	/// Time formatting options for str::fmt_time().
	enum class Time {
		ymd, ymd_hm, ymd_hms, ymd_hmsm,
		ymd_w, ymd_w_hm, ymd_w_hms, ymd_w_hmsm,
		hm, hms, hmsm, sm,
	};

	[[nodiscard]] std::wstring fmt_time(const FILETIME &ft, Time format);
	[[nodiscard]] std::wstring fmt_time(const SYSTEMTIME &st, Time format);

	/// Splits a string by a given delimiter.
	class Split final {
	public:
		constexpr Split(std::wstring &&src, std::wstring &&delim, size_t max = std::dynamic_extent) :
			_text{std::move(src)}, _delim{std::move(delim)}, _buf{}, _pBuf{nullptr},
			_max{max}, _count{0}, _iBase{0}, _iHead{0} { }

		[[nodiscard]] const std::wstring* next();
		[[nodiscard]] constexpr const std::wstring* current() const { return _pBuf; }
		void reset();
		[[nodiscard]] std::vector<std::wstring> to_vec();
		[[nodiscard]] constexpr Iterator<Split, std::wstring> begin() { return Iterator<Split, std::wstring>{this}; }
		[[nodiscard]] constexpr Iterator<Split, std::wstring> end()   { return Iterator<Split, std::wstring>{}; }
	private:
		std::wstring _text, _delim, _buf, *_pBuf;
		size_t _max, _count, _iBase, _iHead;
	};

	/// Splits a string by line.
	class SplitLine final {
	public:
		constexpr explicit SplitLine(std::wstring &&src)
			: _splitter{std::move(src), _guess_linebreak(src)} { }

		[[nodiscard]] const std::wstring* next()                          { return _splitter.next(); }
		[[nodiscard]] constexpr const std::wstring* current() const       { return _splitter.current(); }
		void reset()                                                      { _splitter.reset(); }
		[[nodiscard]] std::vector<std::wstring> to_vec()                  { return _splitter.to_vec(); }
		[[nodiscard]] constexpr Iterator<SplitLine, std::wstring> begin() { return Iterator<SplitLine, std::wstring>{this}; }
		[[nodiscard]] constexpr Iterator<SplitLine, std::wstring> end()   { return Iterator<SplitLine, std::wstring>{}; }
	private:
		[[nodiscard]] static const WCHAR* _guess_linebreak(StrView s);
		Split _splitter;
	};

}

namespace wd {

	/// Calls OutputDebugString() with formatting.
	template<typename ...Args>
	void dbg([[maybe_unused]] StrView format, [[maybe_unused]] Args &&...args) {
	#ifdef _DEBUG
		const std::wstring s = str::fmt(format, std::forward<Args>(args)...);
		OutputDebugStringW(s.c_str());
		OutputDebugStringW(L"\n");
	#endif
	}

}
