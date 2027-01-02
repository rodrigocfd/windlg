#include "sys.h"
#include "ole2.h"
using std::expected;
using std::initializer_list;
using std::pair;
using std::span;
using std::unexpected;
using std::vector;
using std::wstring_view;
using std::wstring;
using namespace wd;

expected<DWORD, DWORD> wd::run_cmd_sync(StrView cmdLine) {
	SECURITY_ATTRIBUTES sa{
		.nLength = sizeof(SECURITY_ATTRIBUTES),
		.bInheritHandle = TRUE,
	};
	STARTUPINFOW si{
		.cb = sizeof(STARTUPINFOW),
		.dwFlags = STARTF_USESHOWWINDOW,
		.wShowWindow = SW_SHOW,
	};
	PROCESS_INFORMATION pi{};
	DWORD exitCode = 1; // returned by executed program
	wstring cmdLine2{cmdLine.sv()}; // https://devblogs.microsoft.com/oldnewthing/20090601-00/?p=18083

	if (!CreateProcessW(nullptr, cmdLine2.data(), &sa, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) [[unlikely]] {
		return unexpected{GetLastError()};
	}

	WaitForSingleObject(pi.hProcess, INFINITE); // block the thread until the process finishes
	GetExitCodeProcess(pi.hProcess, &exitCode);
	CloseHandle(pi.hThread);
	CloseHandle(pi.hProcess);
	return exitCode;
}

expected<vector<BYTE>, wstring> wd::run_cmd_sync_out(StrView cmdLine) {
	SECURITY_ATTRIBUTES sa{
		.nLength = sizeof(SECURITY_ATTRIBUTES),
		.bInheritHandle = TRUE,
	};

	HANDLE hRead = nullptr, hWrite = nullptr;
	if (!CreatePipe(&hRead, &hWrite, &sa, 0)) [[unlikely]] {
		return unexpected{L"CreatePipe failed:\n" + str::fmt_err(GetLastError())};
	}

	if (!SetHandleInformation(hRead, HANDLE_FLAG_INHERIT, 0)) [[unlikely]] {
		CloseHandle(hRead);
		CloseHandle(hWrite);
		return unexpected{L"SetHandleInformation failed:\n" + str::fmt_err(GetLastError())};
	}

	STARTUPINFOW si{
		.cb = sizeof(STARTUPINFOW),
		.dwFlags = STARTF_USESTDHANDLES,
		.hStdInput = GetStdHandle(STD_INPUT_HANDLE),
		.hStdOutput = hWrite,
		.hStdError = hWrite,
	};
	PROCESS_INFORMATION pi{};
	wstring cmdLine2{cmdLine.sv()}; // https://devblogs.microsoft.com/oldnewthing/20090601-00/?p=18083

	BOOL ok = CreateProcessW(nullptr, cmdLine2.data(), nullptr, nullptr,
		TRUE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi);
	DWORD err = GetLastError();
	CloseHandle(hWrite);
	if (!ok) [[unlikely]] {
		CloseHandle(hRead);
		return unexpected{L"SetHandleInformation failed:\n" + str::fmt_err(err)};
	}

	vector<BYTE> out{};
	BYTE buffer[256] = {0};
	DWORD bytesRead = 0;
	while (ReadFile(hRead, buffer, sizeof(buffer), &bytesRead, nullptr) && bytesRead)
		out.insert(out.end(), buffer, buffer + bytesRead);

	CloseHandle(hRead);
	WaitForSingleObject(pi.hProcess, INFINITE); // block the thread until the process finishes
	CloseHandle(pi.hThread);
	CloseHandle(pi.hProcess);
	return out;
}


StopWatch::StopWatch()
	: _freq{}, _t0{}
{
	QueryPerformanceFrequency(&_freq);
	restart();
}

StopWatch& StopWatch::restart() {
	QueryPerformanceCounter(&_t0);
	return *this;
}

size_t StopWatch::ellapsed_ms() const {
	LARGE_INTEGER tNow{};
	QueryPerformanceCounter(&tNow);

	const ULONGLONG ticks = static_cast<ULONGLONG>(tNow.QuadPart - _t0.QuadPart);
	return static_cast<size_t>((ticks * 1000 + _freq.QuadPart / 2) / _freq.QuadPart); // round ms
}

wstring StopWatch::ellapsed_fmt() const {
	const size_t totalMs = ellapsed_ms();
	const size_t SEC  = 1000;
	const size_t MIN  = 60 * SEC;
	const size_t HOUR = 60 * MIN;

	const size_t hour = (totalMs - (totalMs % HOUR)) / HOUR;
	size_t min = totalMs - hour * HOUR;
	min = (min - (min % MIN)) / MIN;
	size_t sec = totalMs - hour * HOUR - min * MIN;
	sec = (sec - (sec % SEC)) / SEC;
	const size_t ms = totalMs - hour * HOUR - min * MIN - sec * SEC;

	if      (hour > 0) return str::fmt(L"%u:%02u:%02u.%03u", hour, min, sec, ms);
	if      (min > 0)  return str::fmt(L"%u:%02u.%03u", min, sec, ms);
	else if (sec > 0)  return str::fmt(L"%g s", static_cast<float>(totalMs) / SEC);
	else               return str::fmt(L"%u ms", totalMs);
}


expected<File, DWORD> File::open_read_only(StrView filePath) {
	File f{};
	f._hFile = CreateFileW(filePath.c_str(), GENERIC_READ,
		FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
	if (!f._hFile || f._hFile == INVALID_HANDLE_VALUE) [[unlikely]] {
		return unexpected{GetLastError()};
	}
	return f;
}

expected<File, DWORD> File::open_rw(StrView filePath) {
	File f{};
	f._hFile = CreateFileW(filePath.c_str(), GENERIC_READ | GENERIC_WRITE,
		0, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
	if (!f._hFile || f._hFile == INVALID_HANDLE_VALUE) [[unlikely]] {
		return unexpected{GetLastError()};
	}
	return f;
}

File& File::operator=(File &&other) {
	(void)close();
	std::swap(_hFile, other._hFile);
	return *this;
}

expected<void, DWORD> File::close() {
	if (_hFile) {
		BOOL b = CloseHandle(_hFile);
		_hFile = nullptr;
		if (!b) [[unlikely]] {
			return unexpected{GetLastError()};
		}
	}
	return {};
}

expected<vector<BYTE>, DWORD> File::read(size_t numBytes) const {
	expected<size_t, DWORD> szFile = size();
	if (!szFile) [[unlikely]] {
		return unexpected{szFile.error()};
	}

	vector<BYTE> buf{};
	buf.resize(std::min(numBytes, *szFile), 0x00);

	DWORD read = 0;
	if (!ReadFile(_hFile, buf.data(), static_cast<DWORD>(buf.size()), &read, nullptr)) [[unlikely]] {
		return unexpected{GetLastError()};
	}
	return buf;
}

expected<size_t, DWORD> File::size() const {
	LARGE_INTEGER sz{};
	if (!GetFileSizeEx(_hFile, &sz)) [[unlikely]] {
		return unexpected{GetLastError()};
	}
	return static_cast<size_t>(sz.QuadPart);
}

expected<FILETIME, DWORD> File::time_created() const {
	FILETIME ftUtc{}, ftLocal{};
	if (!GetFileTime(_hFile, &ftUtc, nullptr, nullptr)) [[unlikely]] {
		return unexpected{GetLastError()};
	}
	FileTimeToLocalFileTime(&ftUtc, &ftLocal);
	return ftLocal;
}

expected<FILETIME, DWORD> File::time_last_access() const {
	FILETIME ftUtc{}, ftLocal{};
	if (!GetFileTime(_hFile, nullptr, &ftUtc, nullptr)) [[unlikely]] {
		return unexpected{GetLastError()};
	}
	FileTimeToLocalFileTime(&ftUtc, &ftLocal);
	return ftLocal;
}

expected<FILETIME, DWORD> File::time_last_write() const {
	FILETIME ftUtc{}, ftLocal{};
	if (!GetFileTime(_hFile, nullptr, nullptr, &ftUtc)) [[unlikely]] {
		return unexpected{GetLastError()};
	}
	FileTimeToLocalFileTime(&ftUtc, &ftLocal);
	return ftLocal;
}

expected<void, DWORD> File::truncate() {
	LARGE_INTEGER off{}; // zero
	if (!SetFilePointerEx(_hFile, off, nullptr, FILE_BEGIN)) [[unlikely]] {
		return unexpected{GetLastError()};
	}
	return {};
}

expected<void, DWORD> File::write(span<const BYTE> src) {
	DWORD written = 0;
	if (!WriteFile(_hFile, src.data(), static_cast<DWORD>(src.size()), &written, nullptr)) [[unlikely]] {
		return unexpected{GetLastError()};
	}
	return {};
}


const DirIter::Info* DirIter::next() {
	if (_findPath.empty()) { // first pass
		if (!path::is_dir(_dirPath)) [[unlikely]] {
			reset();
			return nullptr;
		}

		_findPath.reserve(_dirPath.length() + 2); // will be used in FindFirstFile(); ends in "\\*"
		_findPath = _dirPath;
		if (!_findPath.ends_with(L'\\'))
			_findPath.append(L"\\");

		_cur.path.reserve(_findPath.length() + 20); // arbitrary; used to return values to caller
		_findPath.append(L"*");
		_hFind = FindFirstFileW(_findPath.c_str(), &_wfd);
		if (_hFind == INVALID_HANDLE_VALUE) {
			if (DWORD err = GetLastError(); err != ERROR_FILE_NOT_FOUND) [[unlikely]] {
			#ifdef _DEBUG
				dbg(L"FindFirstFile failed.\n" + str::fmt_err(err));
			#endif
			}
			reset();
			return nullptr;
		}
	} else { // subsequent passes
		if (BOOL ok = FindNextFileW(_hFind, &_wfd); !ok) {
			if (DWORD err = GetLastError(); err != ERROR_NO_MORE_FILES) [[unlikely]] {
			#ifdef _DEBUG
				dbg(L"FindNextFile failed.\n" + str::fmt_err(err));
			#endif
			}
			reset();
			return nullptr;
		}
	}

	wstring_view foundName{_wfd.cFileName};
	if (foundName == L"." || foundName == L"..") // skip these
		return next(); // recursively

	_cur.path = _findPath;
	_cur.path.resize(_cur.path.length() - 1); // remove asterisk, now ends in "\\"
	_cur.path.append(foundName);
	path::capitalize(_cur.path);

	_cur.size = static_cast<size_t>((static_cast<ULONGLONG>(_wfd.nFileSizeHigh) << 32) | _wfd.nFileSizeLow);
	_cur.is_archive = _wfd.dwFileAttributes & FILE_ATTRIBUTE_ARCHIVE;
	_cur.is_compressed = _wfd.dwFileAttributes & FILE_ATTRIBUTE_COMPRESSED;
	_cur.is_dir = _wfd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY;
	_cur.is_encrypted = _wfd.dwFileAttributes & FILE_ATTRIBUTE_ENCRYPTED;
	_cur.is_hidden = _wfd.dwFileAttributes & FILE_ATTRIBUTE_HIDDEN;
	_cur.is_read_only = _wfd.dwFileAttributes & FILE_ATTRIBUTE_READONLY;
	_cur.is_sparse = _wfd.dwFileAttributes & FILE_ATTRIBUTE_SPARSE_FILE;
	_cur.is_system = _wfd.dwFileAttributes & FILE_ATTRIBUTE_SYSTEM;
	_cur.is_temp = _wfd.dwFileAttributes & FILE_ATTRIBUTE_TEMPORARY;

	FileTimeToLocalFileTime(&_wfd.ftCreationTime, &_cur.time_created); // originally in UTC
	FileTimeToLocalFileTime(&_wfd.ftLastAccessTime, &_cur.time_last_access);
	FileTimeToLocalFileTime(&_wfd.ftLastWriteTime, &_cur.time_last_write);

	_pCur = &_cur;
	return _pCur;
}

void DirIter::reset() {
	_findPath.clear();
	_cur = {};
	_pCur = nullptr;
	if (_hFind && _hFind != INVALID_HANDLE_VALUE)
		FindClose(_hFind);
	_hFind = nullptr;
	_wfd = {0};
}

vector<wstring> DirIter::to_vec() {
	if (!path::is_dir(_dirPath)) [[unlikely]] {
		return {};
	}

	vector<wstring> results{};
	results.reserve(20); // arbitrary
	while (const Info *pInfo = next())
		results.emplace_back(pInfo->path);
	return results;
}

const DirIter::Info* DirIterDeep::next() {
	if (_pDeep) {
		if (const DirIter::Info *pFound = _pDeep->next(); pFound) {
			return pFound;
		} else {
			delete _pDeep;
			_pDeep = nullptr;
			return next();
		}
	} else {
		if (const DirIter::Info *pFound = _shallow.next(); pFound && pFound->is_dir) {
			_pDeep = new DirIterDeep{pFound->path}; // recursively
			return next();
		} else {
			return pFound;
		}
	}
}

void DirIterDeep::reset() {
	if (_pDeep) {
		delete _pDeep;
		_pDeep = nullptr;
	}
	_shallow.reset();
}

vector<wstring> DirIterDeep::to_vec() {
	vector<wstring> results{};
	results.reserve(20); // arbitrary
	while (const DirIter::Info *pInfo = next())
		results.emplace_back(pInfo->path);
	return results;
}


const IniFile::Entry* IniFile::Section::entry_ptr(StrView keyName) const {
	for (auto &&entry : entries) {
		if (entry.key == keyName.sv())
			return &entry;
	}
	return nullptr; // not found
}

const wstring* IniFile::Section::val_ptr(StrView keyName) const {
	const Entry *pEntry = entry_ptr(keyName);
	return pEntry ? &pEntry->val : nullptr;
}

expected<void, wstring> IniFile::load(StrView iniPath) {
	auto rawText = file::read_str(iniPath);
	if (!rawText) [[unlikely]] {
		return unexpected{rawText.error()};
	}
	sections.clear();

	Section curSection{};
	str::SplitLine lines{std::move(*rawText)};

	wstring lineBuf{};
	while (const wstring *pLine = lines.next()) {
		lineBuf = *pLine;
		str::trim_spaces(lineBuf);
		if (lineBuf.empty() || lineBuf[0] == L'#' || lineBuf[0] == L';')
			continue; // skip blank and comment

		if (lineBuf[0] == L'[' && pLine->back() == L']') { // [section] ?
			if (!curSection.name.empty()) {
				sections.emplace_back(std::move(curSection));
				curSection = Section{};
			}
			curSection.name = pLine->substr(1, pLine->length() - 2); // begin new section
		} else if (!curSection.name.empty()) {
			str::Split parts{std::move(lineBuf), L"="}; // assume well-formed
			wstring key = *parts.next();
			wstring val = *parts.next();
			curSection.entries.emplace_back(std::move(key), std::move(val)); // new entry
		}
	}

	if (!curSection.name.empty()) // for the last section
		sections.emplace_back(std::move(curSection));

	_iniPath = iniPath.sv(); // store path
	return {};
}

expected<void, DWORD> IniFile::save_as(StrView newIniPath, StrView lineBreak) {
	if (newIniPath.empty()) [[unlikely]] {
		return unexpected{ERROR_BAD_PATHNAME};
	}

	size_t sz = 0;
	for (auto &&sec : sections) { // 1st pass counts size
		sz += 1 + sec.name.length() + 1 + lineBreak.length();
		for (auto &&kv : sec.entries)
			sz += kv.key.length() + 1 + kv.val.length() + lineBreak.length();
		sz += lineBreak.length();
	}

	wstring outBuf{};
	outBuf.reserve(sz);

	for (auto &&sec : sections) { // 2nd pass copies to buffer
		outBuf.push_back(L'[');
		outBuf.append(sec.name);
		outBuf.push_back(L']');
		outBuf.append(lineBreak.sv());

		for (auto &&kv : sec.entries) {
			outBuf.append(kv.key);
			outBuf.push_back(L'=');
			outBuf.append(kv.val);
			outBuf.append(lineBreak.sv());
		}

		outBuf.append(lineBreak.sv());
	}
	outBuf.resize(outBuf.length() - lineBreak.length()); // remove last double line break

	const vector<BYTE> outBlob = str::to_utf8_blob(outBuf);
	if (auto e = file::write(newIniPath, outBlob); !e) [[unlikely]] {
		return unexpected{e.error()};
	}
	_iniPath = newIniPath.sv(); // save new path
	return {};
}

const IniFile::Section* IniFile::section_ptr(StrView sectionName) const {
	for (auto &&section : sections) {
		if (section.name == sectionName.sv())
			return &section;
	}
	return nullptr; // not found
}

const IniFile::Entry* IniFile::entry_ptr(StrView sectionName, StrView keyName) const {
	const Section *pSection = section_ptr(sectionName);
	return pSection ? pSection->entry_ptr(keyName) : nullptr;
}

const wstring* IniFile::val_ptr(StrView sectionName, StrView keyName) const {
	const Entry *pEntry = entry_ptr(sectionName, keyName);
	return pEntry ? &pEntry->val : nullptr;
}


expected<VersionInfo, DWORD> VersionInfo::load(StrView exePath) {
	WCHAR exePathBuf[MAX_PATH] = {0};
	if (exePath.empty()) {
		GetModuleFileNameW(nullptr, exePathBuf, ARRAYSIZE(exePathBuf)); // if not specified, get own EXE info
	} else {
		std::copy(exePath.begin(), exePath.end(), exePathBuf);
	}

	const DWORD sz = GetFileVersionInfoSizeW(exePathBuf, nullptr);
	if (!sz) [[unlikely]] {
		return unexpected{GetLastError()};
	}

	vector<BYTE> data(sz, 0);
	if (BOOL ok = GetFileVersionInfoW(exePathBuf, 0, sz, data.data()); !ok) [[unlikely]] {
		return unexpected{GetLastError()};
	}

	VS_FIXEDFILEINFO *pVsffi = nullptr;
	if (BOOL ok = VerQueryValueW(data.data(), L"\\", reinterpret_cast<void**>(&pVsffi), nullptr); !ok) [[unlikely]] {
		return unexpected{GetLastError()};
	}

	VersionInfo vi{};
	vi.version[0] = HIWORD(pVsffi->dwFileVersionMS);
	vi.version[1] = LOWORD(pVsffi->dwFileVersionMS);
	vi.version[2] = HIWORD(pVsffi->dwFileVersionLS);
	vi.version[3] = LOWORD(pVsffi->dwFileVersionLS);

	struct Block final {
		LANGID langId = 0;
		WORD   codePage = 0;
	};
	Block *pBlock = nullptr;
	VerQueryValueW(data.data(), L"\\VarFileInfo\\Translation", reinterpret_cast<void**>(&pBlock), nullptr);

	initializer_list<pair<const WCHAR*, wstring*>> keysVals = {
		{L"Comments",         &vi.comments},
		{L"CompanyName",      &vi.companyName},
		{L"FileDescription",  &vi.fileDescription},
		{L"FileVersion",      &vi.fileVersion},
		{L"InternalName",     &vi.internalName},
		{L"LegalCopyright",   &vi.legalCopyright},
		{L"LegalTrademarks",  &vi.legalTrademarks},
		{L"OriginalFilename", &vi.originalFilename},
		{L"ProductName",      &vi.productName},
		{L"ProductVersion",   &vi.productVersion},
		{L"PrivateBuild",     &vi.privateBuild},
		{L"SpecialBuild",     &vi.specialBuild},
	};
	wstring f{};
	for (auto [key, pVal] : keysVals) {
		f = str::fmt(L"\\StringFileInfo\\%04x%04x\\%s", pBlock->langId, pBlock->codePage, key);
		WCHAR *pStr = nullptr;
		VerQueryValueW(data.data(), f.c_str(), reinterpret_cast<void**>(&pStr), nullptr);
		if (pStr)
			pVal->insert(0, pStr);
	}

	return vi;
}


OleInit::~OleInit() {
	OleUninitialize();
}

OleInit::OleInit() {
	OleInitialize(nullptr);
}


expected<vector<BYTE>, DWORD> file::read_bytes(StrView filePath) {
	auto f = File::open_read_only(filePath);
	if (!f) [[unlikely]] {
		return unexpected{f.error()};
	}
	auto bin = f->read();
	if (!bin) [[unlikely]] {
		return unexpected{f.error()};
	}
	return bin;
}

expected<wstring, wstring> file::read_str(StrView filePath) {
	auto bin = read_bytes(filePath);
	if (!bin) [[unlikely]] {
		return unexpected{str::fmt_err(bin.error())};
	}
	auto s = str::parse(*bin);
	if (!s) [[unlikely]] {
		return unexpected{s.error()};
	}
	return s;
}

expected<FILETIME, DWORD> file::time_created(StrView filePath) {
	auto f = File::open_read_only(filePath);
	if (!f) [[unlikely]] {
		return unexpected{f.error()};
	}
	auto ft = f->time_created();
	if (!ft) [[unlikely]] {
		return unexpected{ft.error()};
	}
	return ft;
}

expected<FILETIME, DWORD> file::time_last_access(StrView filePath) {
	auto f = File::open_read_only(filePath);
	if (!f) [[unlikely]] {
		return unexpected{f.error()};
	}
	auto ft = f->time_last_access();
	if (!ft) [[unlikely]] {
		return unexpected{ft.error()};
	}
	return ft;
}

expected<FILETIME, DWORD> file::time_last_write(StrView filePath) {
	auto f = File::open_read_only(filePath);
	if (!f) [[unlikely]] {
		return unexpected{f.error()};
	}
	auto ft = f->time_last_write();
	if (!ft) [[unlikely]] {
		return unexpected{ft.error()};
	}
	return ft;
}

expected<size_t, DWORD> wd::file::size(StrView filePath) {
	auto f = File::open_read_only(filePath);
	if (!f) [[unlikely]] {
		return unexpected{f.error()};
	}
	auto sz = f->size();
	if (!sz) [[unlikely]] {
		return unexpected{sz.error()};
	}
	return sz;
}

expected<void, DWORD> file::write(StrView filePath, span<const BYTE> src) {
	auto f = File::open_rw(filePath);
	if (!f) [[unlikely]] {
		return unexpected{f.error()};
	}
	if (auto e = f->truncate(); !e) [[unlikely]] {
		return unexpected{e.error()};
	}
	if (auto e = f->write(src); !e) [[unlikely]] {
		return unexpected{e.error()};
	}
	return {};
}


wstring& path::capitalize(wstring &filePath) {
	GetLongPathNameW(filePath.c_str(), filePath.data(),
		static_cast<DWORD>(filePath.length() + 1)); // assume wstring null terminator room
	str::capitalize(filePath);
	return filePath;
}

wstring path::dir_from(StrView filePath) {
	if (filePath.empty()) [[unlikely]] {
		return {};
	}
	const size_t slashIdx = filePath.sv().find_last_of(L"\\");
	if (slashIdx == wstring_view::npos) [[unlikely]] {
		return {}; // the whole string is the filename
	}
	return wstring{filePath.sv().substr(0, slashIdx)}; // won't include trailing backslash
}

wstring path::exe_dir() {
	WCHAR buf[MAX_PATH] = {0};
	GetModuleFileNameW(nullptr, buf, ARRAYSIZE(buf));
	wstring theDir = dir_from(buf);
	#ifdef _DEBUG
		theDir = dir_from(theDir); // in debug mode, go up another dir level
	#endif
	return theDir;
}

bool path::exists(StrView filePath) {
	return GetFileAttributesW(filePath.c_str()) != INVALID_FILE_ATTRIBUTES;
}

wstring path::filename_from(StrView filePath) {
	if (filePath.empty()) [[unlikely]] {
		return {};
	}
	const size_t slashIdx = filePath.sv().find_last_of(L"\\");
	if (slashIdx == wstring_view::npos) [[unlikely]] {
		return std::wstring{filePath.sv()}; // the whole string is the filename
	}
	return wstring{filePath.sv().substr(slashIdx + 1)};
}

bool path::is_dir(StrView filePath) {
	const DWORD attrs = GetFileAttributesW(filePath.c_str());
	return attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_DIRECTORY);
}

wstring path::remove_ext(StrView filePath) {
	wstring path2{filePath.sv()};
	if (size_t dotPos = path2.find_last_of(L'.'); dotPos != wstring::npos) [[likely]] {
		path2.resize(dotPos);
	}
	return path2;
}
