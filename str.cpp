#include "str.h"
#include <combaseapi.h>
using std::expected;
using std::initializer_list;
using std::pair;
using std::span;
using std::string_view;
using std::unexpected;
using std::vector;
using std::wstring_view;
using std::wstring;
using namespace wd;
using namespace wd::str;

CoString::~CoString() {
	if (_p) {
		CoTaskMemFree(_p);
		_p = nullptr;
	}
}

CoString& CoString::operator=(CoString &&other) {
	this->~CoString();
	std::swap(_p, other._p);
	return *this;
}

expected<void, HRESULT> CoString::alloc(const WCHAR *s) {
	this->~CoString();
	_p = reinterpret_cast<WCHAR*>(CoTaskMemAlloc(sizeof(WCHAR) * (lstrlenW(s) + 1)));
	if (!_p) [[unlikely]] {
		return unexpected{E_OUTOFMEMORY};
	}
	lstrcpyW(_p, s);
	return {};
}


wstring& str::capitalize(wstring &s) {
	s[0] = str::to_upper(s[0]);
	return s;
}

int str::cmp_i(StrView a, StrView b) {
	return lstrcmpiW(a.c_str(), b.c_str());
}

[[nodiscard]] static constexpr bool starts_ends_first_check(StrView s, StrView part) {
	if (part.empty())
		return true;
	if (s.empty() || part.length() > s.length())
		return false;
	return true;
}

bool str::ends_with_i(StrView s, initializer_list<StrView> suffixes) {
	for (auto &&suffix : suffixes) {
		if (!starts_ends_first_check(s, suffix))
			continue;
		if (!lstrcmpiW(s.c_str() + s.length() - suffix.length(), suffix.c_str()))
			return true;
	}
	return false;
}

bool str::starts_with_i(StrView s, initializer_list<StrView> prefixes) {
	for (auto &&prefix : prefixes) {
		if (!starts_ends_first_check(s, prefix))
			continue;

		bool starts = true;
		for (size_t i = 0; i < prefix.length(); ++i) {
			if (to_upper(s[i]) != to_upper(*(prefix.begin() + i))) {
				starts = false;
				break;
			}
		}
		if (starts)
			return true;
	}
	return false;
}

bool str::ends_with_i(StrView s, WCHAR ch) {
	if (s.empty())
		return false;
	return to_upper(s[s.length() - 1]) == to_upper(ch);
}

bool str::starts_with_i(StrView s, WCHAR ch) {
	if (s.empty())
		return false;
	return to_upper(s[0]) == to_upper(ch);
}

wstring str::fmt_bytes(ULONGLONG numBytes) {
	const ULONGLONG KB = 1024;
	const ULONGLONG MB = 1024 * KB;
	const ULONGLONG GB = 1024 * MB;
	const ULONGLONG TB = 1024 * GB;
	const ULONGLONG PB = 1024 * TB;
	const ULONGLONG EB = 1024 * PB;

	if      (numBytes < KB) return fmt(L"%u bytes", numBytes);
	else if (numBytes < MB) return fmt(L"%.2f KB", static_cast<double>(numBytes) / KB);
	else if (numBytes < GB) return fmt(L"%.2f MB", static_cast<double>(numBytes) / MB);
	else if (numBytes < TB) return fmt(L"%.2f GB", static_cast<double>(numBytes) / GB);
	else if (numBytes < PB) return fmt(L"%.2f TB", static_cast<double>(numBytes) / TB);
	else if (numBytes < EB) return fmt(L"%.2f PB", static_cast<double>(numBytes) / PB);
	else                    return fmt(L"%.2f EB", static_cast<double>(numBytes) / EB);
}

wstring str::fmt_err(HRESULT errCode, bool prefixWithCode) {
	WCHAR *pBuf = nullptr;
	const DWORD nChars = FormatMessageW(
		FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
		nullptr, errCode, LANG_USER_DEFAULT, reinterpret_cast<WCHAR*>(&pBuf), 0, nullptr);
	if (!nChars) [[unlikely]] {
		return L"FAILED TO FORMAT ERROR"; // shouldn't really happen
	}
	wstring errMsg{pBuf};
	LocalFree(pBuf);
	trim_right(errMsg, L"\r\n");

	if (prefixWithCode) {
		return (errCode > 0xffff)
			? fmt(L"[0x%04x_%04x] %s", HIWORD(errCode), LOWORD(errCode), errMsg)
			: fmt(L"[0x%04x %u] %s", errCode, errCode, errMsg);
	}
	return errMsg;
}

enum class Encoding { unknown, ansi, win_1252, utf8, utf16_be, utf16_le, utf32_be, utf32_le, scsu, bocu1 };

static constexpr bool guess_utf8(span<const BYTE> blob) {
	span<const BYTE>::iterator p = blob.begin(); // https://stackoverflow.com/a/1031773/6923555
	while (p != blob.end() && *p) {
		if ( // ASCII
			// use p[0] <= 0x7f to allow ASCII control characters
			p[0] == 0x09 ||
			p[0] == 0x0a ||
			p[0] == 0x0d ||
			(0x20 <= p[0] && p[0] <= 0x7e)
		) {
			std::advance(p, 1);
			continue;
		}

		if ( // non-overlong 2-byte
			(0xc2 <= p[0] && p[0] <= 0xdf) &&
			(0x80 <= p[1] && p[1] <= 0xbf)
		) {
			std::advance(p, 2);
			continue;
		}

		if (( // excluding overlongs
			p[0] == 0xe0 &&
			(0xa0 <= p[1] && p[1] <= 0xbf) &&
			(0x80 <= p[2] && p[2] <= 0xbf)
		) || ( // straight 3-byte
			((0xe1 <= p[0] && p[0] <= 0xec) ||
				p[0] == 0xee ||
				p[0] == 0xef) &&
			(0x80 <= p[1] && p[1] <= 0xbf) &&
			(0x80 <= p[2] && p[2] <= 0xbf)
		) || ( // excluding surrogates
			p[0] == 0xed &&
			(0x80 <= p[1] && p[1] <= 0x9f) &&
			(0x80 <= p[2] && p[2] <= 0xbf)
		)) {
			std::advance(p, 3);
			continue;
		}

		if (( // planes 1-3
			p[0] == 0xf0 &&
			(0x90 <= p[1] && p[1] <= 0xbf) &&
			(0x80 <= p[2] && p[2] <= 0xbf) &&
			(0x80 <= p[3] && p[3] <= 0xbf)
		) || ( // planes 4-15
			(0xf1 <= p[0] && p[0] <= 0xf3) &&
			(0x80 <= p[1] && p[1] <= 0xbf) &&
			(0x80 <= p[2] && p[2] <= 0xbf) &&
			(0x80 <= p[3] && p[3] <= 0xbf)
		) || ( // plane 16
			p[0] == 0xf4 &&
			(0x80 <= p[1] && p[1] <= 0x8f) &&
			(0x80 <= p[2] && p[2] <= 0xbf) &&
			(0x80 <= p[3] && p[3] <= 0xbf)
		)) {
			std::advance(p, 4);
			continue;
		}

		return false; // none of the conditions were accepted, not UTF-8
	}
	return true; // all the conditions accepted through the whole byte source
}

static pair<Encoding, size_t> guess_encoding(span<const BYTE> blob) {
	auto match = [&blob](span<BYTE> bom) constexpr -> bool {
		return (blob.size() >= bom.size())
			&& std::equal(blob.begin(), blob.begin() + bom.size(), bom.begin(), bom.end());
	};

	BYTE utf8[] = {0xef, 0xbb, 0xbf}; // UTF-8 BOM
	if (match(utf8))
		return {Encoding::utf8, ARRAYSIZE(utf8)}; // BOM size in bytes

	BYTE utf16be[] = {0xfe, 0xff};
	if (match(utf16be))
		return {Encoding::utf16_be, ARRAYSIZE(utf16be)};

	BYTE utf16le[] = {0xff, 0xfe};
	if (match(utf16le))
		return {Encoding::utf16_le, ARRAYSIZE(utf16le)};

	BYTE utf32be[] = {0x00, 0x00, 0xfe, 0xff};
	if (match(utf32be))
		return {Encoding::utf32_be, ARRAYSIZE(utf32be)};

	BYTE utf32le[] = {0xff, 0xfe, 0x00, 0x00};
	if (match(utf32le))
		return {Encoding::utf32_le, ARRAYSIZE(utf32le)};

	BYTE scsu[] = {0x0e, 0xfe, 0xff};
	if (match(scsu))
		return pair{Encoding::scsu, ARRAYSIZE(scsu)};

	BYTE bocu1[] = {0xfb, 0xee, 0x28};
	if (match(bocu1))
		return pair{Encoding::bocu1, ARRAYSIZE(bocu1)};

	if (guess_utf8(blob))
		return pair{Encoding::utf8, 0}; // UTF-8 without BOM

	bool hasNonAnsiChar = false;
	for (auto &&ch : blob) {
		if (ch > 0x7f) {
			hasNonAnsiChar = true;
			break;
		}
	}

	return hasNonAnsiChar
		? pair{Encoding::win_1252, 0} // by exclusion, not assertive
		: pair{Encoding::ansi, 0};
}

static wstring parse_ansi(span<const BYTE> blob) {
	wstring ret{};
	if (!blob.empty()) {
		ret.resize(static_cast<int>(blob.size()));
		for (int i = 0; i < static_cast<int>(blob.size()); ++i) {
			if (blob[i] == 0x00) { // found terminating null
				ret.resize(i);
				return ret;
			}
			ret[i] = static_cast<WCHAR>(blob[i]); // brute-force conversion
		}
	}
	return ret; // data didn't have a terminating null
}

static wstring parse_encoded(span<const BYTE> blob, UINT codePage) {
	wstring ret{};
	if (!blob.empty()) {
		const int neededLen = MultiByteToWideChar(codePage, 0,
			reinterpret_cast<const char*>(blob.data()), static_cast<int>(blob.size()), nullptr, 0);
		ret.resize(neededLen);
		MultiByteToWideChar(codePage, 0, reinterpret_cast<const char*>(blob.data()),
			static_cast<int>(blob.size()), &ret[0], neededLen);
	}
	return ret;
}

static wstring parse_utf16(std::span<const BYTE> blob, bool isLE) {
	span<const WORD> wsrc{reinterpret_cast<const WORD*>(blob.data()), blob.size() / 2}; // will discard an odd byte
	wstring ret{};
	ret.reserve(static_cast<int>(wsrc.size()));
	for (auto &&ch : wsrc)
		ret.push_back(isLE ? ch : MAKEWORD(HIBYTE(ch), LOBYTE(ch)));
	return ret;
}

expected<wstring, wstring> str::parse(span<const BYTE> blob) {
	if (blob.empty())
		return {};

	const auto [enc, szBom] = guess_encoding(blob);
	blob = blob.subspan(szBom); // skip BOM, if any

	switch (enc) {
	using enum Encoding;
		case unknown:
		case ansi:     return parse_ansi(blob);
		case win_1252: return parse_encoded(blob, 1252);
		case utf8:     return parse_encoded(blob, CP_UTF8);
		case utf16_be: return parse_utf16(blob, false);
		case utf16_le: return parse_utf16(blob, true);
		case utf32_be: return unexpected{L"UTF-32 big endian: encoding not implemented."};
		case utf32_le: return unexpected{L"UTF-32 little endian: encoding not implemented."};
		case scsu:     return unexpected{L"Standard compression scheme for Unicode: encoding not implemented."};
		case bocu1:    return unexpected{L"Binary ordered compression for Unicode: encoding not implemented."};
		default:       return unexpected{L"Unknown encoding."};
	}
}

wstring& str::remove_diacritics(wstring &s) {
	constexpr const WCHAR *diacritics   = L"ÁáÀàÃãÂâÄäÉéÈèÊêËëÍíÌìÎîÏïÓóÒòÕõÔôÖöÚúÙùÛûÜüÇçÅåÐðÑñØøÝýÿ"; // file must be UTF-8 with BOM
	constexpr const WCHAR *replacements = L"AaAaAaAaAaEeEeEeEeIiIiIiIiOoOoOoOoOoUuUuUuUuCcAaDdNnOoYyy";

	for (auto &&ch : s) {
		const WCHAR *pDiac = diacritics;
		const WCHAR *pRepl = replacements;
		while (*pDiac) {
			if (ch == *pDiac)
				ch = *pRepl; // in-place replacement
			++pDiac;
			++pRepl;
		}
	}
	return s;
}

wstring& str::to_lower(wstring &s) {
	CharLowerW(s.data());
	return s;
}

wstring& str::to_upper(wstring &s) {
	CharUpperW(s.data());
	return s;
}

WCHAR str::to_lower(WCHAR ch) {
	return static_cast<WCHAR>(
		reinterpret_cast<ULONG_PTR>(CharLowerW(reinterpret_cast<LPWSTR>(static_cast<ULONG_PTR>(ch)))));
}

WCHAR str::to_upper(WCHAR ch) {
	return static_cast<WCHAR>(
		reinterpret_cast<ULONG_PTR>(CharUpperW(reinterpret_cast<LPWSTR>(static_cast<ULONG_PTR>(ch)))));
}

size_t str::to_size_t(StrView s, size_t base) {
	return static_cast<size_t>(std::stoull(s.c_str(), nullptr, static_cast<int>(base)));
}

vector<BYTE> str::to_utf8_blob(const wstring &s, bool writeBom) {
	vector<BYTE> buf{};
	if (!s.empty()) {
		constexpr BYTE utf8bom[] = {0xef, 0xbb, 0xbf};
		const size_t szBom = writeBom ? ARRAYSIZE(utf8bom) : 0; // zero if we won't write the BOM

		const size_t neededLen = WideCharToMultiByte(CP_UTF8, 0,
			s.c_str(), static_cast<int>(s.length()), nullptr, 0, nullptr, 0);
		buf.resize(neededLen + szBom);

		if (writeBom)
			memcpy(buf.data(), utf8bom, szBom);

		WideCharToMultiByte(CP_UTF8, 0, s.c_str(), static_cast<int>(s.length()),
			reinterpret_cast<char*>(buf.data() + szBom),
			static_cast<int>(neededLen), nullptr, nullptr);
	}
	return buf;
}

wstring str::to_wide(string_view s) {
	wstring wide{};
	wide.reserve(s.length());
	for (auto &&ch : s)
		wide.push_back(ch);
	return wide;
}

wstring& str::trim_left(wstring &s, StrView anyChars) {
	size_t offset = 0;
	for (auto &&ch : s) {
		bool foundChar = false;
		for (auto &&chTrim : anyChars) {
			if (ch == chTrim) {
				++offset;
				foundChar = true;
				break;
			}
		}

		if (!foundChar)
			break;
	}

	for (size_t i = 0; i < s.length() - offset; ++i)
		s[i] = s[i + offset]; // move chars back
	s.resize(s.length() - offset);
	return s;
}

wstring& str::trim_right(wstring &s, StrView anyChars) {
	size_t lastIdx = s.length();
	for (size_t i = s.length(); i-- > 0; ) {
		bool foundChar = false;
		for (auto &&chTrim : anyChars) {
			if (s[i] == chTrim) {
				lastIdx = i;
				foundChar = true;
				break;
			}
		}

		if (!foundChar)
			break;
	}

	s.resize(lastIdx);
	return s;
}

wstring& str::trim_spaces(wstring &s) {
	constexpr const WCHAR *spaces = L" \f\n\r\t\v"; // https://en.cppreference.com/w/cpp/string/byte/isspace.html
	return trim_left(trim_right(s, spaces), spaces);
}

wstring str::fmt_time(const FILETIME &ft, str::Time format) {
	SYSTEMTIME st{};
	FileTimeToSystemTime(&ft, &st);
	return fmt_time(st, format);
}

wstring str::fmt_time(const SYSTEMTIME &st, str::Time format) {
	constexpr const WCHAR* week[] = {L"Sun", L"Mon", L"Tue", L"Wed", L"Thu", L"Fri", L"Sat"};
	switch (format) {
	using enum Time;
		case ymd:        return fmt(L"%04u-%02u-%02u", st.wYear, st.wMonth, st.wDay);
		case ymd_hm:     return fmt(L"%04u-%02u-%02u %02u:%02u", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute);
		case ymd_hms:    return fmt(L"%04u-%02u-%02u %02u:%02u:%02u", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
		case ymd_hmsm:   return fmt(L"%04u-%02u-%02u %02u:%02u:%02u.%03u", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond, st.wMilliseconds);
		case ymd_w:      return fmt(L"%04u-%02u-%02u %s", st.wYear, st.wMonth, st.wDay, week[st.wDayOfWeek]);
		case ymd_w_hm:   return fmt(L"%04u-%02u-%02u %s %02u:%02u", st.wYear, st.wMonth, st.wDay, week[st.wDayOfWeek], st.wHour, st.wMinute);
		case ymd_w_hms:  return fmt(L"%04u-%02u-%02u %s %02u:%02u:%02u", st.wYear, st.wMonth, st.wDay, week[st.wDayOfWeek], st.wHour, st.wMinute, st.wSecond);
		case ymd_w_hmsm: return fmt(L"%04u-%02u-%02u %s %02u:%02u:%02u.%03u", st.wYear, st.wMonth, st.wDay, week[st.wDayOfWeek], st.wHour, st.wMinute, st.wSecond, st.wMilliseconds);
		case hm:         return fmt(L"%02u:%02u", st.wHour, st.wMinute);
		case hms:        return fmt(L"%02u:%02u:%02u", st.wHour, st.wMinute, st.wSecond);
		case hmsm:       return fmt(L"%02u:%02u:%02u.%03u", st.wHour, st.wMinute, st.wSecond, st.wMilliseconds);
		case sm:         return fmt(L"%02u.%03u", st.wSecond, st.wMilliseconds);
		default: [[unlikely]]
			return L"UNKNOWN TIME FORMAT"; // should never happen
	}
}


const wstring* Split::next() {
	if (_text.empty() || !_max) [[unlikely]] {
		reset();
		_count = std::dynamic_extent;
		return nullptr;
	} else if (_delim.empty()) [[unlikely]] {
		_count = std::dynamic_extent; // exhaust
		_pBuf = &_text;
		return _pBuf; // one single element with everything
	}

	if (_count < _max) {
		_buf.clear();
		_iHead = _text.find(_delim, _iHead);
		if (_iHead == wstring::npos) { // not found
			_buf.insert(0, _text, _iBase, _text.length() - _iBase); // append the rest
			_count = std::dynamic_extent; // exhaust
			_pBuf = &_buf;
			return _pBuf;
		}
		_buf.insert(0, _text, _iBase, _iHead - _iBase);
		++_count;
		_iHead += _delim.length(); // now points to 1st char after delimiter
		_iBase = _iHead;
		_pBuf = &_buf;
		return _pBuf;
	}
	reset();
	return nullptr;
}

void Split::reset() {
	_buf.clear();
	_pBuf = nullptr;
	_max = _count = _iBase = _iHead = 0;
}

vector<wstring> Split::to_vec() {
	reset();
	if (_text.empty() || !_max) [[unlikely]] {
		return {};
	} else if (_delim.empty()) [[unlikely]] {
		return {_text}; // one single element with everything
	}

	size_t total = 1, iHead = 0;
	while (total < _max) { // 1st pass counts the occurrences to prealloc; benchmarks proved it's about 2.7x faster
		iHead = _text.find(_delim, iHead);
		if (iHead == wstring::npos)
			break; // not found
		++total;
		iHead += _delim.length(); // now points to 1st char after delimiter
	}

	vector<wstring> results{};
	results.reserve(total);
	while (const wstring *pStr = next())
		results.emplace_back(*pStr);
	return results;
}

const WCHAR* SplitLine::_guess_linebreak(StrView s) {
	const WCHAR *lineBreak = nullptr; // default: unknown
	for (size_t i = 0; i < s.length(); ++i) { // guess linebreak
		if (s[i] == L'\r') {
			lineBreak = (s[i + 1] == L'\n') ? L"\r\n" : L"\r"; // report the first one
			break;
		} else if (s[i] == L'\n') {
			lineBreak = (s[i + 1] == L'\r') ? L"\n\r" : L"\n";
			break;
		}
	}
	return lineBreak;
}
