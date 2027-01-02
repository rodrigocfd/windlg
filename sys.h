#pragma once
#include "str.h"
#include <combaseapi.h>
#include <process.h>

namespace wd {

	/// Calls CreateProcess() to run the command line synchronously.
	std::expected<DWORD, DWORD> run_cmd_sync(StrView cmdLine);

	/// Calls CreateProcess() to run the command line synchronously, returning stdout.
	std::expected<std::vector<BYTE>, std::wstring> run_cmd_sync_out(StrView cmdLine);

	/// Spawns a new, detached thread with _beginthreadex(), and runs the lambda.
	template<typename F>
		requires std::invocable<F> && std::same_as<std::invoke_result_t<F>, void>
	void run_new_thread(F &&fun) {
		struct Context final {
			std::decay_t<F> fun;
			static unsigned __stdcall entry_point(void *param) {
				Context *pCtx = static_cast<Context*>(param);
				pCtx->fun();
				delete pCtx;
				return 0;
			}
		};

		Context *pCtx = new Context{std::forward<F>(fun)};
		uintptr_t hThread = _beginthreadex(nullptr, 0, &Context::entry_point, pCtx, 0, nullptr);
		if (!hThread) [[unlikely]] {
			delete pCtx;
		} else [[likely]] {
			CloseHandle(reinterpret_cast<HANDLE>(hThread));
		}
	}

	/// Measures a time interval.
	class StopWatch final {
	public:
		StopWatch();
		StopWatch& restart();
		size_t ellapsed_ms() const;
		std::wstring ellapsed_fmt() const;
	private:
		LARGE_INTEGER _freq, _t0;
	};

	/// Manages an HFILE.
	class File final {
	public:
		~File() { (void)close(); }

		[[nodiscard]] static std::expected<File, DWORD> open_read_only(StrView filePath);
		[[nodiscard]] static std::expected<File, DWORD> open_rw(StrView filePath);

		constexpr File(File &&other) : _hFile{other._hFile} { other._hFile = nullptr; }
		File& operator=(File &&other);

		std::expected<void, DWORD> close();
		[[nodiscard]] constexpr HANDLE hfile() const { return _hFile; }
		[[nodiscard]] std::expected<std::vector<BYTE>, DWORD> read(size_t numBytes = std::dynamic_extent) const;
		[[nodiscard]] std::expected<size_t, DWORD> size() const;
		[[nodiscard]] std::expected<FILETIME, DWORD> time_created() const;
		[[nodiscard]] std::expected<FILETIME, DWORD> time_last_access() const;
		[[nodiscard]] std::expected<FILETIME, DWORD> time_last_write() const;
		std::expected<void, DWORD> truncate();
		std::expected<void, DWORD> write(std::span<const BYTE> src);

		template<std::input_iterator It>
		std::expected<void, DWORD> write(It first, It last) { return write(&(*first), std::distance(first, last)); }
	private:
		constexpr File() : _hFile{nullptr} { }
		HANDLE _hFile;
	};

	/// Iterates over files and folders inside a folder, not recursively.
	class DirIter final {
	public:
		/// File information retrieved during the iteration.
		struct Info final {
			std::wstring path{};
			size_t size = 0;
			bool is_archive = false;
			bool is_compressed = false;
			bool is_dir = false;
			bool is_encrypted = false;
			bool is_hidden = false;
			bool is_read_only = false;
			bool is_sparse = false;
			bool is_system = false;
			bool is_temp = false;
			FILETIME time_created{};
			FILETIME time_last_access{};
			FILETIME time_last_write{};
		};

		~DirIter() { reset(); }
		explicit DirIter(StrView dirPath)
			: _dirPath{dirPath.sv()}, _findPath{}, _cur{}, _pCur{nullptr}, _hFind{nullptr}, _wfd{} { }

		[[nodiscard]] const Info* next();
		[[nodiscard]] constexpr const Info* current() const     { return _pCur; }
		void reset();
		[[nodiscard]] std::vector<std::wstring> to_vec();
		[[nodiscard]] constexpr Iterator<DirIter, Info> begin() { return Iterator<DirIter, Info>{this}; }
		[[nodiscard]] constexpr Iterator<DirIter, Info> end()   { return Iterator<DirIter, Info>{}; }
	private:
		std::wstring _dirPath, _findPath;
		Info _cur;
		const Info *_pCur;
		HANDLE _hFind;
		WIN32_FIND_DATAW _wfd;
	};

	/// Iterates over files inside a folder, recursively.
	class DirIterDeep final {
	public:
		~DirIterDeep() { reset(); }
		explicit DirIterDeep(StrView dirPath)
			: _shallow{dirPath}, _pDeep{nullptr} { }

		[[nodiscard]] const DirIter::Info* next();
		[[nodiscard]] constexpr const DirIter::Info* current() const         { return _pDeep ? _pDeep->current() : _shallow.current(); }
		void reset();
		[[nodiscard]] std::vector<std::wstring> to_vec();
		[[nodiscard]] constexpr Iterator<DirIterDeep, DirIter::Info> begin() { return Iterator<DirIterDeep, DirIter::Info>{this}; }
		[[nodiscard]] constexpr Iterator<DirIterDeep, DirIter::Info> end()   { return Iterator<DirIterDeep, DirIter::Info>{}; }
	private:
		DirIter _shallow;
		DirIterDeep *_pDeep;
	};

	/// Manages an INI file.
	class IniFile final {
	public:
		/// An entry of a Section of an IniFile.
		struct Entry final {
			std::wstring key{}, val{};
		};

		/// A section of an IniFile.
		struct Section final {
			std::wstring name{};
			std::vector<Entry> entries{};

			[[nodiscard]] const Entry* entry_ptr(StrView keyName) const;
			[[nodiscard]] const std::wstring* val_ptr(StrView keyName) const;
			[[nodiscard]] Entry* entry_ptr(StrView keyName)      { return const_cast<Entry*>(std::as_const(*this).entry_ptr(keyName)); }
			[[nodiscard]] std::wstring* val_ptr(StrView keyName) { return const_cast<std::wstring*>(std::as_const(*this).val_ptr(keyName)); }
		};

		IniFile() = default;
		std::vector<Section> sections{};

		std::expected<void, std::wstring> load(StrView iniPath);
		std::expected<void, DWORD> save_as(StrView newIniPath, StrView lineBreak = L"\r\n");
		std::expected<void, DWORD> save(StrView lineBreak = L"\r\n") { return save_as(_iniPath, lineBreak); }

		[[nodiscard]] constexpr const std::wstring& ini_path() const              { return _iniPath; }
		[[nodiscard]] const Section* section_ptr(StrView sectionName) const;
		[[nodiscard]] const Entry* entry_ptr(StrView sectionName, StrView keyName) const;
		[[nodiscard]] const std::wstring* val_ptr(StrView sectionName, StrView keyName) const;
		[[nodiscard]] Section* section_ptr(StrView sectionName)                   { return const_cast<Section*>(std::as_const(*this).section_ptr(sectionName)); }
		[[nodiscard]] Entry* entry_ptr(StrView sectionName, StrView keyName)      { return const_cast<Entry*>(std::as_const(*this).entry_ptr(sectionName, keyName)); }
		[[nodiscard]] std::wstring* val_ptr(StrView sectionName, StrView keyName) { return const_cast<std::wstring*>(std::as_const(*this).val_ptr(sectionName, keyName)); }
	private:
		std::wstring _iniPath{};
	};

	/// Version information from an EXE file.
	struct VersionInfo final {
	public:
		static std::expected<VersionInfo, DWORD> load(StrView exePath = {});

		WORD version[4] = {0};
		std::wstring comments{};
		std::wstring companyName{};
		std::wstring fileDescription{};
		std::wstring fileVersion{};
		std::wstring internalName{};
		std::wstring legalCopyright{};
		std::wstring legalTrademarks{};
		std::wstring originalFilename{};
		std::wstring productName{};
		std::wstring productVersion{};
		std::wstring privateBuild{};
		std::wstring specialBuild{};
	private:
		VersionInfo() = default;
	};

	/// Automates OleInitialize and OleUninitialize calls.
	class OleInit final {
	public:
		~OleInit();
		OleInit();
	};

	/// Templated COM smart pointer.
	template<typename T>
		requires std::is_base_of_v<IUnknown, T>
	class ComPtr final {
	public:
		~ComPtr() { release(); }
		ComPtr() = default;
		constexpr explicit ComPtr(T *p) : _p{p} { }

		ComPtr(const ComPtr &other) { operator=(other); }
		ComPtr& operator=(const ComPtr &other) {
			release();
			if (other._p) {
				other._p->AddRef(); // we're effectively cloning the COM pointer
				_p = other._p;
			}
			return *this;
		}

		constexpr ComPtr(ComPtr &&other) : _p{other._p} { other._p = nullptr; }
		ComPtr& operator=(ComPtr &&other) {
			release();
			std::swap(_p, other._p);
			return *this;
		}

		ComPtr& operator=(T *p) {
			release();
			_p = p; // take ownership
			return *this;
		}

		[[nodiscard]] constexpr T* operator->() const { return _p; }
		[[nodiscard]] constexpr T* ptr() const        { return _p; }

		template<typename Q = T>
		[[nodiscard]] constexpr Q** pptr() { return reinterpret_cast<Q**>(&_p); }

		[[nodiscard]] T* leak() {
			T *ptr = _p;
			_p = nullptr;
			return ptr;
		}

		std::expected<void, HRESULT> co_create_instance(REFCLSID clsid, DWORD clsctx = CLSCTX_INPROC_SERVER) {
			release();
			if (HRESULT hr = CoCreateInstance(clsid, nullptr, clsctx, IID_PPV_ARGS(&_p)); FAILED(hr)) [[unlikely]] {
				return std::unexpected{hr};
			}
			return {};
		}

		template<typename Q>
			requires std::is_base_of_v<IUnknown, Q>
		[[nodiscard]] std::expected<ComPtr<Q>, HRESULT> query_interface() const {
			Q *pQueried = nullptr;
			if (HRESULT hr = _p->QueryInterface(IID_PPV_ARGS(&pQueried)); FAILED(hr)) [[unlikely]] {
				return std::unexpected{hr};
			}
			return ComPtr<Q>{pQueried};
		}

		void release() {
			if (_p) {
				_p->Release();
				_p = nullptr;
			}
		}

	private:
		T *_p = nullptr;
	};

}

/// File utilities.
namespace wd::file {

	[[nodiscard]] std::expected<std::vector<BYTE>, DWORD> read_bytes(StrView filePath);
	[[nodiscard]] std::expected<std::wstring, std::wstring> read_str(StrView filePath);
	[[nodiscard]] std::expected<FILETIME, DWORD> time_created(StrView filePath);
	[[nodiscard]] std::expected<FILETIME, DWORD> time_last_access(StrView filePath);
	[[nodiscard]] std::expected<FILETIME, DWORD> time_last_write(StrView filePath);
	[[nodiscard]] std::expected<size_t, DWORD> size(StrView filePath);
	std::expected<void, DWORD> write(StrView filePath, std::span<const BYTE> src);

	template<std::input_iterator It>
	std::expected<void, DWORD> write(StrView filePath, It first, It last) { return write(filePath, {first, last}); }

}

/// Path utilities.
namespace wd::path {

	std::wstring& capitalize(std::wstring &filePath);
	[[nodiscard]] std::wstring dir_from(StrView filePath);
	[[nodiscard]] std::wstring exe_dir();
	[[nodiscard]] bool exists(StrView filePath);
	[[nodiscard]] std::wstring filename_from(StrView filePath);
	[[nodiscard]] bool is_dir(StrView filePath);
	[[nodiscard]] std::wstring remove_ext(StrView filePath);

}

namespace _wd_internal {
	[[nodiscard]] constexpr size_t filetime64(const FILETIME &ft) {
		return (static_cast<std::uint64_t>(ft.dwHighDateTime) << 32) | static_cast<std::uint64_t>(ft.dwLowDateTime);
	}
}

[[nodiscard]] constexpr std::strong_ordering operator<=>(const FILETIME &a, const FILETIME &b) { return _wd_internal::filetime64(a) <=> _wd_internal::filetime64(b); }
[[nodiscard]] constexpr bool operator==(const FILETIME &a, const FILETIME &b)                  { return _wd_internal::filetime64(a) == _wd_internal::filetime64(b); }
